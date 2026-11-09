/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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
#include "content/browser/ohos/date_time_chooser_ohos.h"
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "base/functional/callback_helpers.h"
#include "base/run_loop.h"
#include "base/test/mock_callback.h"
#include "base/test/test_future.h"
#include "content/public/test/test_renderer_host.h"
#include "mojo/public/cpp/system/functions.h"

namespace content {
class DateTimeChooserOHOSTest : public RenderViewHostTestHarness {
 public:
  void SetUp() override {
    RenderViewHostTestHarness::SetUp();
    chooser_ = std::make_unique<DateTimeChooserOHOS>(web_contents());
  }

  void TearDown() override {
    chooser_.reset();
    RenderViewHostTestHarness::TearDown();
  }


 protected:
  std::unique_ptr<DateTimeChooserOHOS> chooser_;
};

// RAII type that intercepts mojom::ReportBadMessage() calls.
class BadMessageHelper {
 public:
  BadMessageHelper() { mojo::SetDefaultProcessErrorHandler(callback_.Get()); }
  ~BadMessageHelper() {
    mojo::SetDefaultProcessErrorHandler(base::NullCallback());
  }

  // This callback is invoked when a bad message arrives.
  base::MockRepeatingCallback<void(const std::string&)>& callback() {
    return callback_;
  }

 private:
  base::MockRepeatingCallback<void(const std::string&)> callback_;
  // mojo::ReportBadMessage() needs a MessageDispatchContext.
  mojo::Message dummy_message_{0, 0, 0, 0, nullptr};
  mojo::internal::MessageDispatchContext context_{&dummy_message_};
};

TEST_F(DateTimeChooserOHOSTest, NotifyResult_CallbackIsNull) {
  testing::internal::CaptureStderr();
  chooser_->NotifyResult(true, 123.45);
  std::string err_log = testing::internal::GetCapturedStderr();
  EXPECT_NE(err_log.find("DateTimeCallback is null"), std::string::npos);
}

TEST_F(DateTimeChooserOHOSTest, OpenDateTimeDialog) {
  BadMessageHelper bad_message_helper;
  EXPECT_CALL(bad_message_helper.callback(),
              Run("DateTimeChooserOHOS: Previous picker's binding isn't closed."));
  mojo::Remote<blink::mojom::DateTimeChooser> date_time_chooser_remote;
  chooser_->OnDateTimeChooserReceiver(
      date_time_chooser_remote.BindNewPipeAndPassReceiver());
  auto value = blink::mojom::DateTimeDialogValue::New();
  base::test::TestFuture<bool, double> future;
  chooser_->OpenDateTimeDialog(std::move(value), future.GetCallback());
  chooser_->OpenDateTimeDialog(std::move(value), future.GetCallback());
}

TEST_F(DateTimeChooserOHOSTest, NotifyResult_Success) {
  mojo::Remote<blink::mojom::DateTimeChooser> date_time_chooser_remote;
  chooser_->OnDateTimeChooserReceiver(
      date_time_chooser_remote.BindNewPipeAndPassReceiver());
  auto value = blink::mojom::DateTimeDialogValue::New();
  base::test::TestFuture<bool, double> future;
  chooser_->OpenDateTimeDialog(std::move(value), future.GetCallback());
  ASSERT_FALSE(chooser_->GetDialogValue().is_null());
  chooser_->NotifyResult(true, 123.45);
  EXPECT_TRUE(future.Wait());
  auto [success, dialog_value] = future.Take();
  EXPECT_TRUE(success);
  EXPECT_EQ(dialog_value, 123.45);
  // The dialog value must be cleared after a successful NotifyResult, so a
  // second NotifyResult hits the "DateTimeCallback is null" branch instead of
  // double-responding to the already-consumed renderer callback.
  EXPECT_TRUE(chooser_->GetDialogValue().is_null());
  testing::internal::CaptureStderr();
  chooser_->NotifyResult(true, 456.78);
  std::string err_log = testing::internal::GetCapturedStderr();
  EXPECT_NE(err_log.find("DateTimeCallback is null"), std::string::npos);
  // The TestFuture callback must have been consumed exactly once: the second
  // NotifyResult must not produce another result set.
  EXPECT_FALSE(future.IsReady());
}

// Scenario: a picker request is pending (OpenDateTimeDialog without
// NotifyResult) and the chooser is then destroyed. The pending renderer
// callback must be answered exactly once with (false, 0), so the renderer
// side does not wait forever on a dangling callback.
TEST_F(DateTimeChooserOHOSTest, Destructor_RespondsPendingCallbackWithFailure) {
  mojo::Remote<blink::mojom::DateTimeChooser> date_time_chooser_remote;
  chooser_->OnDateTimeChooserReceiver(
      date_time_chooser_remote.BindNewPipeAndPassReceiver());
  auto value = blink::mojom::DateTimeDialogValue::New();
  base::MockOnceCallback<void(bool, double)> response_callback;
  EXPECT_CALL(response_callback, Run(false, 0));
  chooser_->OpenDateTimeDialog(std::move(value), response_callback.Get());
  // Destroy the chooser with the callback still pending.
  chooser_.reset();
  testing::Mock::VerifyAndClearExpectations(&response_callback);
}

// Scenario: a picker request is pending and the renderer drops the mojo
// pipe (peer disconnect). The disconnect handler must answer the pending
// callback exactly once with (false, 0), clear the stored dialog value and
// reset the receiver.
TEST_F(DateTimeChooserOHOSTest,
       ConnectionError_RespondsPendingCallbackAndClearsState) {
  mojo::Remote<blink::mojom::DateTimeChooser> date_time_chooser_remote;
  chooser_->OnDateTimeChooserReceiver(
      date_time_chooser_remote.BindNewPipeAndPassReceiver());
  auto value = blink::mojom::DateTimeDialogValue::New();
  base::MockOnceCallback<void(bool, double)> response_callback;
  EXPECT_CALL(response_callback, Run(false, 0));
  chooser_->OpenDateTimeDialog(std::move(value), response_callback.Get());
  ASSERT_FALSE(chooser_->GetDialogValue().is_null());
  // Drop the remote end of the pipe to trigger the disconnect handler
  // (OnDateTimeChooserReceiverConnectionError is private).
  date_time_chooser_remote.reset();
  base::RunLoop().RunUntilIdle();
  testing::Mock::VerifyAndClearExpectations(&response_callback);
  EXPECT_TRUE(chooser_->GetDialogValue().is_null());
  // The pending callback was consumed by the disconnect handler, so a
  // follow-up NotifyResult must hit the "DateTimeCallback is null" branch
  // instead of answering a second time.
  testing::internal::CaptureStderr();
  chooser_->NotifyResult(true, 123.45);
  std::string err_log = testing::internal::GetCapturedStderr();
  EXPECT_NE(err_log.find("DateTimeCallback is null"), std::string::npos);
}
}  // namespace content
