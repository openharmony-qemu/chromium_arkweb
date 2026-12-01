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

#include "content/browser/devtools/protocol/inspector_handler.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/json/json_reader.h"
#include "base/values.h"
#include "content/browser/devtools/protocol/inspector.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/inspector_protocol/crdtp/dispatch.h"
#include "third_party/inspector_protocol/crdtp/frontend_channel.h"
#include "third_party/inspector_protocol/crdtp/json.h"
#include "third_party/inspector_protocol/crdtp/serializable.h"
#include "third_party/inspector_protocol/crdtp/span.h"

namespace content::protocol {

namespace {

// A FrontendChannel stub that records the notifications it receives, so tests
// can assert which Inspector events were emitted by the handler.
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

  // Decodes the most recent notification and returns the value of
  // params.<key> as a string. Returns an empty string when there is none.
  std::string LastNotificationParam(const std::string& key) const {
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
    const std::string* value = params->FindString(key);
    return value ? *value : std::string();
  }

  // Returns the protocol method name of the most recent notification, e.g.
  // "Inspector.targetCrashed".
  std::string LastNotificationMethod() const {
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
    const std::string* method = message->FindString("method");
    return method ? *method : std::string();
  }

 private:
  int notification_count_ = 0;
  std::vector<std::vector<uint8_t>> notifications_;
};

}  // namespace

class InspectorHandlerTest : public testing::Test {
 public:
  void SetUp() override {
    channel_ = std::make_unique<FakeFrontendChannel>();
    dispatcher_ = std::make_unique<crdtp::UberDispatcher>(channel_.get());
    handler_ = std::make_unique<InspectorHandler>();
    handler_->Wire(dispatcher_.get());
  }

 protected:
  std::unique_ptr<FakeFrontendChannel> channel_;
  std::unique_ptr<crdtp::UberDispatcher> dispatcher_;
  std::unique_ptr<InspectorHandler> handler_;
};

TEST_F(InspectorHandlerTest, EnableSucceeds) {
  Response response = handler_->Enable();
  EXPECT_TRUE(response.IsSuccess());
  // Read the state back: with no renderer attached (host_ == nullptr) Enable
  // must not report a crash, so success must come with zero notifications.
  EXPECT_EQ(0, channel_->notification_count());
}

TEST_F(InspectorHandlerTest, EnableIsIdempotent) {
  EXPECT_TRUE(handler_->Enable().IsSuccess());
  EXPECT_TRUE(handler_->Enable().IsSuccess());
  // The second Enable must not have started emitting events either.
  EXPECT_EQ(0, channel_->notification_count());
}

TEST_F(InspectorHandlerTest, DisableSucceeds) {
  EXPECT_TRUE(handler_->Enable().IsSuccess());

  Response response = handler_->Disable();
  EXPECT_TRUE(response.IsSuccess());
  // Read the state back: Disable must leave the frontend wired, so the crash
  // pipeline still works afterwards. A null frontend_ here would crash or
  // silently drop the events.
  handler_->TargetCrashed();
  handler_->TargetReloadedAfterCrash();
  EXPECT_EQ(2, channel_->notification_count());
}

TEST_F(InspectorHandlerTest, TargetReloadedBeforeCrashIsNotSent) {
  // Before any crash, TargetReloadedAfterCrash is a no-op: the handler only
  // sends the event if TargetCrashed was previously observed in this session.
  handler_->TargetReloadedAfterCrash();
  EXPECT_EQ(0, channel_->notification_count());
}

TEST_F(InspectorHandlerTest, TargetCrashedSendsEvent) {
  handler_->TargetCrashed();
  EXPECT_EQ(1, channel_->notification_count());
  // Assert the event identity, not just "some bytes were emitted".
  EXPECT_EQ("Inspector.targetCrashed", channel_->LastNotificationMethod());
}

TEST_F(InspectorHandlerTest, TargetReloadedAfterCrashSentAfterCrash) {
  // Crash first, then reload-after-crash must produce a notification.
  handler_->TargetCrashed();
  EXPECT_EQ(1, channel_->notification_count());

  handler_->TargetReloadedAfterCrash();
  EXPECT_EQ(2, channel_->notification_count());
  EXPECT_EQ("Inspector.targetReloadedAfterCrash",
            channel_->LastNotificationMethod());
}

TEST_F(InspectorHandlerTest, TargetDetachedSendsReason) {
  handler_->TargetDetached("Render process gone.");
  EXPECT_EQ(1, channel_->notification_count());
  // The reason must survive the round trip, not just trigger an event.
  EXPECT_EQ("Inspector.detached", channel_->LastNotificationMethod());
  EXPECT_EQ("Render process gone.",
            channel_->LastNotificationParam("reason"));
}

TEST_F(InspectorHandlerTest, ReloadAfterCrashLatchesForSession) {
  // target_crashed_ latches for the session: once a crash happened, all
  // subsequent TargetReloadedAfterCrash calls keep emitting the event.
  handler_->TargetCrashed();
  handler_->TargetReloadedAfterCrash();
  handler_->TargetReloadedAfterCrash();
  EXPECT_EQ(3, channel_->notification_count());
}

}  // namespace content::protocol
