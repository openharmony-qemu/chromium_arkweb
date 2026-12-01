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

#include "nweb_context_menu_params_impl.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace OHOS::NWeb {
namespace {

class RecordingQuickMenuCallback final : public CefRunQuickMenuCallback {
public:
  void Continue(int commandId, cef_event_flags_t eventFlags) override {
    ++continueCount;
    lastCommand = commandId;
    lastFlags = eventFlags;
  }
  void Cancel() override { ++cancelCount; }

  int continueCount = 0;
  int cancelCount = 0;
  int lastCommand = 0;
  cef_event_flags_t lastFlags = EVENTFLAG_NONE;

private:
  IMPLEMENT_REFCOUNTING(RecordingQuickMenuCallback);
};

TEST(NWebQuickTranslateCallbackTest, ForwardsTranslationThroughExistingCefCallback) {
  CefRefPtr<RecordingQuickMenuCallback> cefCallback =
      new RecordingQuickMenuCallback;
  NWebQuickMenuCallbackImpl callback(cefCallback);
  callback.Continue(kQuickTranslateCommandId, EF_LEFT_MOUSE_BUTTON);
  EXPECT_EQ(cefCallback->continueCount, 1);
  EXPECT_EQ(cefCallback->lastCommand, kQuickTranslateCommandId);
  EXPECT_EQ(cefCallback->lastFlags, EVENTFLAG_LEFT_MOUSE_BUTTON);
  EXPECT_EQ(cefCallback->cancelCount, 0);
}

TEST(NWebQuickTranslateCallbackTest, CancelUsesExistingCefCallback) {
  CefRefPtr<RecordingQuickMenuCallback> cefCallback =
      new RecordingQuickMenuCallback;
  NWebQuickMenuCallbackImpl callback(cefCallback);
  callback.Cancel();
  EXPECT_EQ(cefCallback->continueCount, 0);
  EXPECT_EQ(cefCallback->cancelCount, 1);
}

TEST(NWebQuickTranslateCallbackTest, PreservesExistingEditCommands) {
  CefRefPtr<RecordingQuickMenuCallback> cefCallback =
      new RecordingQuickMenuCallback;
  NWebQuickMenuCallbackImpl callback(cefCallback);
  callback.Continue(QM_EDITFLAG_CAN_PASTE, EF_NONE);
  EXPECT_EQ(cefCallback->continueCount, 1);
  EXPECT_EQ(cefCallback->lastCommand, QM_EDITFLAG_CAN_PASTE);
}

TEST(NWebQuickTranslateCallbackTest,
     AddsCapabilityWithoutReplacingExistingFlags) {
  NWebQuickMenuParamsImpl params(0, 0, 1, 1, QM_EDITFLAG_CAN_PASTE, 0, 0, 0, 0);
  params.EnableQuickTranslate();
  EXPECT_EQ(params.GetEditStateFlags(),
            NWebQuickMenuParams::QM_EF_CAN_PASTE | kQuickTranslateCommandId);
}

} // namespace
} // namespace OHOS::NWeb
