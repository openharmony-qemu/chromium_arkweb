/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "content/browser/devtools/protocol/device_access_handler.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/json/json_reader.h"
#include "base/values.h"
#include "content/browser/devtools/devtools_device_request_prompt_info.h"
#include "content/browser/devtools/protocol/device_access.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/inspector_protocol/crdtp/dispatch.h"
#include "third_party/inspector_protocol/crdtp/frontend_channel.h"
#include "third_party/inspector_protocol/crdtp/json.h"
#include "third_party/inspector_protocol/crdtp/serializable.h"
#include "third_party/inspector_protocol/crdtp/span.h"

namespace content::protocol {

namespace {

// A FrontendChannel stub that records the notifications it receives, so tests
// can assert that DeviceRequestPrompted events were emitted by the handler and
// read back the request id the handler generated.
class FakeFrontendChannel : public crdtp::FrontendChannel {
 public:
  void SendProtocolResponse(
      int call_id,
      std::unique_ptr<crdtp::Serializable> message) override {}
  void SendProtocolNotification(
      std::unique_ptr<crdtp::Serializable> message) override {
    ++notification_count_;
    notifications_.push_back(message->Serialize());
  }
  void FallThrough(int call_id,
                   crdtp::span<uint8_t> method,
                   crdtp::span<uint8_t> message) override {}
  void FlushProtocolNotifications() override {}

  int notification_count() const { return notification_count_; }
  const std::vector<std::vector<uint8_t>>& notifications() const {
    return notifications_;
  }

  // Decodes the most recent DeviceRequestPrompted notification and returns the
  // request id it carries. Returns an empty string when there is none.
  std::string LastPromptRequestId() const {
    if (notifications_.empty()) {
      return std::string();
    }
    std::string json;
    if (!crdtp::json::ConvertCBORToJSON(crdtp::SpanFrom(notifications_.back()),
                                        &json)
             .ok()) {
      return std::string();
    }
    std::optional<base::Value::Dict> message =
        base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
    if (!message) {
      return std::string();
    }
    const base::Value::Dict* params = message->FindDict("params");
    if (!params) {
      return std::string();
    }
    const std::string* id = params->FindString("id");
    return id ? *id : std::string();
  }

 private:
  int notification_count_ = 0;
  std::vector<std::vector<uint8_t>> notifications_;
};

// A fake prompt info so the handler's state machine can be exercised without a
// real device chooser (e.g. the Bluetooth chooser controller).
class FakePromptInfo : public DevtoolsDeviceRequestPromptInfo {
 public:
  explicit FakePromptInfo(
      std::vector<DevtoolsDeviceRequestPromptDevice> devices)
      : devices_(std::move(devices)) {}

  std::vector<DevtoolsDeviceRequestPromptDevice> GetDevices() override {
    return devices_;
  }

  bool SelectDevice(const std::string& device_id) override {
    for (const auto& device : devices_) {
      if (device.id == device_id) {
        selected_device_id_ = device_id;
        return true;
      }
    }
    return false;
  }

  void Cancel() override { ++cancel_count_; }

  int cancel_count() const { return cancel_count_; }
  const std::string& selected_device_id() const { return selected_device_id_; }

 private:
  std::vector<DevtoolsDeviceRequestPromptDevice> devices_;
  std::string selected_device_id_;
  int cancel_count_ = 0;
};

}  // namespace

class DeviceAccessHandlerTest : public testing::Test {
 public:
  void SetUp() override {
    channel_ = std::make_unique<FakeFrontendChannel>();
    dispatcher_ = std::make_unique<crdtp::UberDispatcher>(channel_.get());
    handler_ = std::make_unique<DeviceAccessHandler>();
    handler_->Wire(dispatcher_.get());
    // The protocol methods (Enable/Disable/SelectPrompt/CancelPrompt) are
    // private on DeviceAccessHandler but public on the DeviceAccess::Backend
    // interface it implements, so drive them through the base pointer. This
    // keeps the test black-box and avoids modifying the handler header.
    backend_ = handler_.get();
  }

  // Registers |prompt_info| via UpdateDeviceRequestPrompt and returns the
  // request id the handler generated for it (read from the emitted event).
  std::string RegisterPrompt(DevtoolsDeviceRequestPromptInfo* prompt_info) {
    handler_->UpdateDeviceRequestPrompt(prompt_info);
    return channel_->LastPromptRequestId();
  }

  DispatchResponse Enable() { return backend_->Enable(); }
  DispatchResponse Disable() { return backend_->Disable(); }
  DispatchResponse SelectPrompt(const std::string& id,
                                const std::string& device_id) {
    return backend_->SelectPrompt(id, device_id);
  }
  DispatchResponse CancelPrompt(const std::string& id) {
    return backend_->CancelPrompt(id);
  }

  // Reads back the handler's enabled state through observable protocol
  // behaviour: a disabled domain rejects SelectPrompt with a SERVER_ERROR
  // before it ever looks at the request id.
  bool IsDomainEnabled() {
    return SelectPrompt("probe-request-id", "probe-device-id").Code() !=
           crdtp::DispatchCode::SERVER_ERROR;
  }

 protected:
  std::unique_ptr<FakeFrontendChannel> channel_;
  std::unique_ptr<crdtp::UberDispatcher> dispatcher_;
  std::unique_ptr<DeviceAccessHandler> handler_;
  DeviceAccess::Backend* backend_ = nullptr;
};

TEST_F(DeviceAccessHandlerTest, EnableSucceeds) {
  DispatchResponse response = Enable();
  EXPECT_TRUE(response.IsSuccess());
  // Verify the state actually changed, not just the return value.
  EXPECT_TRUE(IsDomainEnabled());
}

TEST_F(DeviceAccessHandlerTest, EnableIsIdempotent) {
  EXPECT_TRUE(Enable().IsSuccess());
  EXPECT_TRUE(IsDomainEnabled());
  EXPECT_TRUE(Enable().IsSuccess());
  // A second Enable must not toggle the domain back off.
  EXPECT_TRUE(IsDomainEnabled());
}

TEST_F(DeviceAccessHandlerTest, DisableSucceeds) {
  EXPECT_TRUE(Enable().IsSuccess());
  EXPECT_TRUE(IsDomainEnabled());

  DispatchResponse response = Disable();
  EXPECT_TRUE(response.IsSuccess());
  // Verify the state actually changed, not just the return value.
  EXPECT_FALSE(IsDomainEnabled());
}

TEST_F(DeviceAccessHandlerTest, SelectPromptNotEnabledFails) {
  DispatchResponse response = SelectPrompt("request-id", "device-id");
  EXPECT_EQ(crdtp::DispatchCode::SERVER_ERROR, response.Code());
  EXPECT_EQ("DeviceAccess domain is not enabled", response.Message());
}

TEST_F(DeviceAccessHandlerTest, SelectPromptUnknownRequestIdFails) {
  EXPECT_TRUE(Enable().IsSuccess());
  DispatchResponse response = SelectPrompt("unknown-request-id", "device-id");
  EXPECT_EQ(crdtp::DispatchCode::INVALID_PARAMS, response.Code());
  EXPECT_EQ("Cannot find request with id", response.Message());
}

TEST_F(DeviceAccessHandlerTest, SelectPromptUnknownDeviceIdFails) {
  EXPECT_TRUE(Enable().IsSuccess());
  FakePromptInfo prompt_info({{"device-1", "Device One"}});
  const std::string request_id = RegisterPrompt(&prompt_info);
  ASSERT_FALSE(request_id.empty());

  DispatchResponse response = SelectPrompt(request_id, "unknown-device");
  EXPECT_EQ(crdtp::DispatchCode::INVALID_PARAMS, response.Code());
  EXPECT_EQ("Cannot find device with deviceId", response.Message());
}

TEST_F(DeviceAccessHandlerTest, SelectPromptValidDeviceSucceeds) {
  EXPECT_TRUE(Enable().IsSuccess());
  FakePromptInfo prompt_info({{"device-1", "Device One"}});
  const std::string request_id = RegisterPrompt(&prompt_info);
  ASSERT_FALSE(request_id.empty());

  DispatchResponse response = SelectPrompt(request_id, "device-1");
  EXPECT_TRUE(response.IsSuccess());
  // Verify the selection reached the prompt info, not just the return value.
  EXPECT_EQ("device-1", prompt_info.selected_device_id());
}

TEST_F(DeviceAccessHandlerTest, CancelPromptNotEnabledFails) {
  DispatchResponse response = CancelPrompt("request-id");
  EXPECT_EQ(crdtp::DispatchCode::SERVER_ERROR, response.Code());
  EXPECT_EQ("DeviceAccess domain is not enabled", response.Message());
}

TEST_F(DeviceAccessHandlerTest, CancelPromptUnknownRequestIdFails) {
  EXPECT_TRUE(Enable().IsSuccess());
  DispatchResponse response = CancelPrompt("unknown-request-id");
  EXPECT_EQ(crdtp::DispatchCode::INVALID_PARAMS, response.Code());
  EXPECT_EQ("Cannot find request with id", response.Message());
}

TEST_F(DeviceAccessHandlerTest, CancelPromptValidRequestCancelsPrompt) {
  EXPECT_TRUE(Enable().IsSuccess());
  FakePromptInfo prompt_info({});
  const std::string request_id = RegisterPrompt(&prompt_info);
  ASSERT_FALSE(request_id.empty());

  DispatchResponse response = CancelPrompt(request_id);
  EXPECT_TRUE(response.IsSuccess());
  EXPECT_EQ(1, prompt_info.cancel_count());
}

TEST_F(DeviceAccessHandlerTest,
       UpdateDeviceRequestPromptEmitsEventWhenEnabled) {
  EXPECT_TRUE(Enable().IsSuccess());
  FakePromptInfo prompt_info({{"device-1", "Device One"}});
  handler_->UpdateDeviceRequestPrompt(&prompt_info);
  EXPECT_EQ(1, channel_->notification_count());
  EXPECT_FALSE(channel_->LastPromptRequestId().empty());
}

TEST_F(DeviceAccessHandlerTest, UpdateDeviceRequestPromptIgnoredWhenDisabled) {
  FakePromptInfo prompt_info({{"device-1", "Device One"}});
  handler_->UpdateDeviceRequestPrompt(&prompt_info);
  EXPECT_EQ(0, channel_->notification_count());
}

TEST_F(DeviceAccessHandlerTest, CleanUpRemovesPromptFromMap) {
  EXPECT_TRUE(Enable().IsSuccess());
  FakePromptInfo prompt_info({});
  const std::string request_id = RegisterPrompt(&prompt_info);
  ASSERT_FALSE(request_id.empty());

  handler_->CleanUpDeviceRequestPrompt(&prompt_info);
  // After cleanup, CancelPrompt with the same id fails because the entry was
  // removed from the map.
  DispatchResponse response = CancelPrompt(request_id);
  EXPECT_EQ(crdtp::DispatchCode::INVALID_PARAMS, response.Code());
  EXPECT_EQ("Cannot find request with id", response.Message());
}

TEST_F(DeviceAccessHandlerTest, DisableClearsPromptMap) {
  EXPECT_TRUE(Enable().IsSuccess());
  FakePromptInfo prompt_info({});
  const std::string request_id = RegisterPrompt(&prompt_info);
  ASSERT_FALSE(request_id.empty());

  EXPECT_TRUE(Disable().IsSuccess());
  // Re-enable so the enabled_ guard no longer short-circuits, leaving the
  // request map as the only thing that can reject the id. This is what makes
  // the assertion below about the map rather than about enabled_.
  EXPECT_TRUE(Enable().IsSuccess());
  DispatchResponse response = CancelPrompt(request_id);
  EXPECT_EQ(crdtp::DispatchCode::INVALID_PARAMS, response.Code());
  EXPECT_EQ("Cannot find request with id", response.Message());
}

}  // namespace content::protocol
