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

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "base/logging.h"
#include <inputmethod/inputmethod_controller_capi.h>
#define private public
#include "arkweb/ohos_adapter_ndk/inputmethodframework_adapter/imf_adapter_impl.h"
#undef private

namespace OHOS::NWeb {

class MockInputMethod {
public:
    MOCK_METHOD(InputMethod_ErrorCode, OH_TextConfig_GetCursorInfo,
                (InputMethod_TextConfig*, InputMethod_CursorInfo**));
    MOCK_METHOD(InputMethod_ErrorCode, OH_CursorInfo_GetRect,
                (InputMethod_CursorInfo*, double*, double*, double*, double*));
    MOCK_METHOD(InputMethod_ErrorCode, OH_CursorInfo_SetRect,
                (InputMethod_CursorInfo*, double, double, double, double));
};

class MockIMFTextListenerAdapter : public IMFTextListenerAdapter {
 public:
  MOCK_METHOD(void, InsertText, (const std::u16string& text), (override));
  MOCK_METHOD(void, DeleteForward, (int32_t length), (override));
  MOCK_METHOD(void, DeleteBackward, (int32_t length), (override));
  MOCK_METHOD(void, SendKeyEventFromInputMethod, (), (override));
  MOCK_METHOD(void,
              SendKeyboardStatus,
              (const IMFAdapterKeyboardStatus& keyboardStatus),
              (override));
  MOCK_METHOD(void,
              SendFunctionKey,
              (std::shared_ptr<IMFAdapterFunctionKeyAdapter> functionKey),
              (override));
  MOCK_METHOD(void, SetKeyboardStatus, (bool status), (override));
  MOCK_METHOD(void,
              MoveCursor,
              (const IMFAdapterDirection direction),
              (override));
  MOCK_METHOD(void,
              HandleSetSelection,
              (int32_t start, int32_t end),
              (override));
  MOCK_METHOD(void, HandleExtendAction, (int32_t action), (override));
  MOCK_METHOD(void,
              HandleSelect,
              (int32_t keyCode, int32_t cursorMoveSkip),
              (override));
  MOCK_METHOD(int32_t, GetTextIndexAtCursor, (), (override));
  MOCK_METHOD(std::u16string,
              GetLeftTextOfCursor,
              (int32_t number),
              (override));
  MOCK_METHOD(std::u16string,
              GetRightTextOfCursor,
              (int32_t number),
              (override));
  MOCK_METHOD(int32_t,
              SetPreviewText,
              (const std::u16string& text, int32_t start, int32_t end),
              (override));
  MOCK_METHOD(void, FinishTextPreview, (), (override));
  MOCK_METHOD(void, SetNeedUnderLine, (bool isNeedUnderline), (override));
  MOCK_METHOD(void,
              AutoFillWithIMFEvent,
              (bool isUsername,
               bool isOtherAccount,
               bool isNewPassword,
               const std::string& content),
              (override));
  MOCK_METHOD(void, KeyboardUpperRightCornerHide, (), (override));
};

class MockIMFTextConfigAdapter : public IMFTextConfigAdapter {
 public:
  MOCK_METHOD(std::shared_ptr<IMFInputAttributeAdapter>,
              GetInputAttribute,
              (),
              (override));
  MOCK_METHOD(std::shared_ptr<IMFCursorInfoAdapter>,
              GetCursorInfo,
              (),
              (override));
  MOCK_METHOD(std::shared_ptr<IMFSelectionRangeAdapter>,
              GetSelectionRange,
              (),
              (override));
  MOCK_METHOD(uint32_t, GetWindowId, (), (override));
  MOCK_METHOD(double, GetPositionY, (), (override));
  MOCK_METHOD(double, GetHeight, (), (override));
};

class MockIMFCursorInfoAdapter : public IMFCursorInfoAdapter {
 public:
  MOCK_METHOD(double, GetLeft, (), (override));
  MOCK_METHOD(double, GetTop, (), (override));
  MOCK_METHOD(double, GetWidth, (), (override));
  MOCK_METHOD(double, GetHeight, (), (override));
};

class MockIMFInputAttributeAdapter : public IMFInputAttributeAdapter {
 public:
  MOCK_METHOD(int32_t, GetInputPattern, (), (override));
  MOCK_METHOD(int32_t, GetEnterKeyType, (), (override));
};

class IMFTextEditorProxyImplTest : public ::testing::Test {
 protected:
  void SetUp() {
    key_adapter_ = std::make_shared<IMFAdapterFunctionKeyAdapterImpl>();
  }
  void TearDown() { key_adapter_.reset(); }
  std::shared_ptr<IMFAdapterFunctionKeyAdapterImpl> key_adapter_ = nullptr;
  MockInputMethod mock;
};

class IMFTextListenerAdapterImplTest : public ::testing::Test {
 protected:
  void SetUp() {
    mock_listener_adapter_ = std::make_shared<MockIMFTextListenerAdapter>();
    listener_adapter_ =
        std::make_shared<IMFTextListenerAdapterImpl>(mock_listener_adapter_);
    key_adapter_ = std::make_shared<IMFAdapterFunctionKeyAdapterImpl>();
  }
  void TearDown() {
    mock_listener_adapter_.reset();
    listener_adapter_.reset();
    key_adapter_.reset();
  }
  std::shared_ptr<IMFTextListenerAdapterImpl> listener_adapter_ = nullptr;
  std::shared_ptr<MockIMFTextListenerAdapter> mock_listener_adapter_ = nullptr;
  std::shared_ptr<IMFAdapterFunctionKeyAdapterImpl> key_adapter_ = nullptr;
};

class IMFAdapterImplTest : public ::testing::Test {
 protected:
  void SetUp() { imf_adapter_ = std::make_shared<IMFAdapterImpl>(); }
  void TearDown() { imf_adapter_.reset(); }
  std::shared_ptr<IMFAdapterImpl> imf_adapter_ = nullptr;
};

  TEST_F(IMFTextEditorProxyImplTest, MoveCursorFunc_AllDirections_Ext) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    ASSERT_NE(proxy, nullptr);
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    EXPECT_CALL(*listener, MoveCursor(IMFAdapterDirection::NONE)).Times(1);
    EXPECT_CALL(*listener, MoveCursor(IMFAdapterDirection::UP)).Times(1);
    EXPECT_CALL(*listener, MoveCursor(IMFAdapterDirection::DOWN)).Times(1);
    EXPECT_CALL(*listener, MoveCursor(IMFAdapterDirection::LEFT)).Times(1);
    EXPECT_CALL(*listener, MoveCursor(IMFAdapterDirection::RIGHT)).Times(1);
    IMFTextEditorProxyImpl::MoveCursorFunc(proxy, IME_DIRECTION_NONE);
    IMFTextEditorProxyImpl::MoveCursorFunc(proxy, IME_DIRECTION_UP);
    IMFTextEditorProxyImpl::MoveCursorFunc(proxy, IME_DIRECTION_DOWN);
    IMFTextEditorProxyImpl::MoveCursorFunc(proxy, IME_DIRECTION_LEFT);
    IMFTextEditorProxyImpl::MoveCursorFunc(proxy, IME_DIRECTION_RIGHT);
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, MoveCursorFunc_UnknownDirection) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    EXPECT_CALL(*listener, MoveCursor(IMFAdapterDirection::NONE)).Times(1);
    IMFTextEditorProxyImpl::MoveCursorFunc(
        proxy, static_cast<InputMethod_Direction>(999));
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, MoveCursorFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    IMFTextEditorProxyImpl::MoveCursorFunc(proxy, IME_DIRECTION_UP);
    IMFTextEditorProxyImpl::MoveCursorFunc(proxy, IME_DIRECTION_DOWN);
    SUCCEED();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, HandleExtendActionFunc_AllActions_Ext) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    EXPECT_CALL(*listener,
                HandleExtendAction(static_cast<int32_t>(
                    IMFAdapterExtendAction::SELECT_ALL)))
        .Times(1);
    EXPECT_CALL(*listener,
                HandleExtendAction(
                    static_cast<int32_t>(IMFAdapterExtendAction::CUT)))
        .Times(1);
    EXPECT_CALL(*listener,
                HandleExtendAction(
                    static_cast<int32_t>(IMFAdapterExtendAction::COPY)))
        .Times(1);
    EXPECT_CALL(*listener,
                HandleExtendAction(
                    static_cast<int32_t>(IMFAdapterExtendAction::PASTE)))
        .Times(1);
    IMFTextEditorProxyImpl::HandleExtendActionFunc(proxy,
                                                    IME_EXTEND_ACTION_SELECT_ALL);
    IMFTextEditorProxyImpl::HandleExtendActionFunc(proxy,
                                                    IME_EXTEND_ACTION_CUT);
    IMFTextEditorProxyImpl::HandleExtendActionFunc(proxy,
                                                    IME_EXTEND_ACTION_COPY);
    IMFTextEditorProxyImpl::HandleExtendActionFunc(proxy,
                                                    IME_EXTEND_ACTION_PASTE);
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, HandleExtendActionFunc_UnknownAction) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    EXPECT_CALL(*listener, HandleExtendAction(0)).Times(1);
    IMFTextEditorProxyImpl::HandleExtendActionFunc(
        proxy, static_cast<InputMethod_ExtendAction>(999));
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, HandleExtendActionFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    IMFTextEditorProxyImpl::HandleExtendActionFunc(proxy,
                                                    IME_EXTEND_ACTION_COPY);
    SUCCEED();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, SendEnterKeyFunc_AllTypes) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    EXPECT_CALL(*listener, SendFunctionKey(testing::_)).Times(9);
    IMFTextEditorProxyImpl::SendEnterKeyFunc(proxy, IME_ENTER_KEY_UNSPECIFIED);
    IMFTextEditorProxyImpl::SendEnterKeyFunc(proxy, IME_ENTER_KEY_NONE);
    IMFTextEditorProxyImpl::SendEnterKeyFunc(proxy, IME_ENTER_KEY_GO);
    IMFTextEditorProxyImpl::SendEnterKeyFunc(proxy, IME_ENTER_KEY_SEARCH);
    IMFTextEditorProxyImpl::SendEnterKeyFunc(proxy, IME_ENTER_KEY_SEND);
    IMFTextEditorProxyImpl::SendEnterKeyFunc(proxy, IME_ENTER_KEY_NEXT);
    IMFTextEditorProxyImpl::SendEnterKeyFunc(proxy, IME_ENTER_KEY_DONE);
    IMFTextEditorProxyImpl::SendEnterKeyFunc(proxy, IME_ENTER_KEY_PREVIOUS);
    IMFTextEditorProxyImpl::SendEnterKeyFunc(proxy, IME_ENTER_KEY_NEWLINE);
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, SendEnterKeyFunc_UnknownType) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    EXPECT_CALL(*listener, SendFunctionKey(testing::_)).Times(1);
    IMFTextEditorProxyImpl::SendEnterKeyFunc(
        proxy, static_cast<InputMethod_EnterKeyType>(999));
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, SendEnterKeyFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    IMFTextEditorProxyImpl::SendEnterKeyFunc(proxy, IME_ENTER_KEY_GO);
    SUCCEED();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, DeleteForwardFunc_WithListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    EXPECT_CALL(*listener, DeleteForward(5)).Times(1);
    IMFTextEditorProxyImpl::DeleteForwardFunc(proxy, 5);
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, DeleteForwardFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    IMFTextEditorProxyImpl::DeleteForwardFunc(proxy, 3);
    SUCCEED();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, DeleteBackwardFunc_WithListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    EXPECT_CALL(*listener, DeleteBackward(7)).Times(1);
    IMFTextEditorProxyImpl::DeleteBackwardFunc(proxy, 7);
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, DeleteBackwardFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    IMFTextEditorProxyImpl::DeleteBackwardFunc(proxy, 2);
    SUCCEED();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, SendKeyboardStatusFunc_WithListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    EXPECT_CALL(*listener, SendKeyboardStatus(IMFAdapterKeyboardStatus::SHOW))
        .Times(1);
    EXPECT_CALL(*listener, SendKeyboardStatus(IMFAdapterKeyboardStatus::HIDE))
        .Times(1);
    IMFTextEditorProxyImpl::SendKeyboardStatusFunc(proxy,
                                                    IME_KEYBOARD_STATUS_SHOW);
    IMFTextEditorProxyImpl::SendKeyboardStatusFunc(proxy,
                                                    IME_KEYBOARD_STATUS_HIDE);
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, SendKeyboardStatusFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    IMFTextEditorProxyImpl::SendKeyboardStatusFunc(proxy,
                                                    IME_KEYBOARD_STATUS_SHOW);
    SUCCEED();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, HandleSetSelectionFunc_WithListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    EXPECT_CALL(*listener, HandleSetSelection(0, 10)).Times(1);
    IMFTextEditorProxyImpl::HandleSetSelectionFunc(proxy, 0, 10);
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, HandleSetSelectionFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    IMFTextEditorProxyImpl::HandleSetSelectionFunc(proxy, 0, 5);
    SUCCEED();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, GetLeftTextOfCursorFunc_WithListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    std::u16string expected = u"abc";
    EXPECT_CALL(*listener, GetLeftTextOfCursor(3))
        .WillOnce(testing::Return(expected));
    char16_t buffer[16] = {0};
    size_t length = 16;
    IMFTextEditorProxyImpl::GetLeftTextOfCursorFunc(proxy, 3, buffer, &length);
    EXPECT_EQ(length, 3u);
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, GetLeftTextOfCursorFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    char16_t buffer[16] = {0};
    size_t length = 16;
    IMFTextEditorProxyImpl::GetLeftTextOfCursorFunc(proxy, 3, buffer, &length);
    SUCCEED();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, GetRightTextOfCursorFunc_WithListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    std::u16string expected = u"xyz";
    EXPECT_CALL(*listener, GetRightTextOfCursor(3))
        .WillOnce(testing::Return(expected));
    char16_t buffer[16] = {0};
    size_t length = 16;
    IMFTextEditorProxyImpl::GetRightTextOfCursorFunc(proxy, 3, buffer, &length);
    EXPECT_EQ(length, 3u);
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, GetRightTextOfCursorFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    char16_t buffer[16] = {0};
    size_t length = 16;
    IMFTextEditorProxyImpl::GetRightTextOfCursorFunc(proxy, 3, buffer, &length);
    SUCCEED();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, GetTextIndexAtCursorFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    int32_t result = IMFTextEditorProxyImpl::GetTextIndexAtCursorFunc(proxy);
    EXPECT_EQ(result, -1);
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, ReceivePrivateCommandFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    InputMethod_PrivateCommand** commands = nullptr;
    int32_t result =
        IMFTextEditorProxyImpl::ReceivePrivateCommandFunc(proxy, commands, 0);
    EXPECT_EQ(result, 0);
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, SetPreviewTextFunc_WithListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    EXPECT_CALL(*listener, SetPreviewText(testing::_, 0, 5))
        .WillOnce(testing::Return(0));
    const char16_t* text = u"hello";
    int32_t result = IMFTextEditorProxyImpl::SetPreviewTextFunc(proxy, text, 5,
                                                                0, 5);
    EXPECT_EQ(result, 0);
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, SetPreviewTextFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    const char16_t* text = u"hello";
    int32_t result = IMFTextEditorProxyImpl::SetPreviewTextFunc(proxy, text, 5,
                                                                0, 5);
    EXPECT_EQ(result, 0);
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, FinishTextPreviewFunc_WithListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    IMFTextEditorProxyImpl::textListener_ =
        std::make_shared<IMFTextListenerAdapterImpl>(listener);
    EXPECT_CALL(*listener, FinishTextPreview()).Times(1);
    IMFTextEditorProxyImpl::FinishTextPreviewFunc(proxy);
    IMFTextEditorProxyImpl::textListener_.reset();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, FinishTextPreviewFunc_NoListener) {
    InputMethod_TextEditorProxy* proxy = OH_TextEditorProxy_Create();
    IMFTextEditorProxyImpl::textListener_ = nullptr;
    IMFTextEditorProxyImpl::FinishTextPreviewFunc(proxy);
    SUCCEED();
    OH_TextEditorProxy_Destroy(proxy);
  }

  TEST_F(IMFTextEditorProxyImplTest, GetTextConfigFunc_WithTextConfig) {
    IMFTextEditorProxyImpl::textConfig_ = OH_TextConfig_Create();
    ASSERT_NE(IMFTextEditorProxyImpl::textConfig_, nullptr);
    InputMethod_TextConfig* config = OH_TextConfig_Create();
    ASSERT_NE(config, nullptr);
    IMFTextEditorProxyImpl::GetTextConfigFunc(nullptr, config);
    EXPECT_NE(config, nullptr);
    OH_TextConfig_Destroy(config);
    IMFTextEditorProxyImpl::DestroyTextConfig();
  }

  TEST_F(IMFTextEditorProxyImplTest, GetTextConfigFunc_NoTextConfig) {
    IMFTextEditorProxyImpl::textConfig_ = nullptr;
    InputMethod_TextConfig* config = OH_TextConfig_Create();
    ASSERT_NE(config, nullptr);
    IMFTextEditorProxyImpl::GetTextConfigFunc(nullptr, config);
    EXPECT_NE(config, nullptr);
    OH_TextConfig_Destroy(config);
  }

  TEST_F(IMFTextEditorProxyImplTest, TextEditorProxyCreate_AndDestroy) {
    std::shared_ptr<MockIMFTextListenerAdapter> listener =
        std::make_shared<MockIMFTextListenerAdapter>();
    InputMethod_TextEditorProxy* proxy =
        IMFTextEditorProxyImpl::TextEditorProxyCreate(listener);
    ASSERT_NE(proxy, nullptr);
    EXPECT_NE(IMFTextEditorProxyImpl::textListener_, nullptr);
    IMFTextEditorProxyImpl::TextEditorProxyDestroy(proxy);
    EXPECT_EQ(IMFTextEditorProxyImpl::textListener_, nullptr);
  }

  TEST_F(IMFTextListenerAdapterImplTest, InsertText_NullListener) {
    listener_adapter_->listener_ = nullptr;
    listener_adapter_->InsertText(u"test");
    SUCCEED();
  }

  TEST_F(IMFTextListenerAdapterImplTest, DeleteForward_NullListener) {
    listener_adapter_->listener_ = nullptr;
    listener_adapter_->DeleteForward(5);
    SUCCEED();
  }

  TEST_F(IMFTextListenerAdapterImplTest, DeleteBackward_NullListener) {
    listener_adapter_->listener_ = nullptr;
    listener_adapter_->DeleteBackward(5);
    SUCCEED();
  }

  TEST_F(IMFTextListenerAdapterImplTest, SendKeyEventFromInputMethod_NullListener) {
    listener_adapter_->listener_ = nullptr;
    listener_adapter_->SendKeyEventFromInputMethod();
    SUCCEED();
  }

  TEST_F(IMFTextListenerAdapterImplTest, SendKeyboardStatus_NullListener) {
    listener_adapter_->listener_ = nullptr;
    listener_adapter_->SendKeyboardStatus(IMFAdapterKeyboardStatus::SHOW);
    SUCCEED();
  }

  TEST_F(IMFTextListenerAdapterImplTest, SendFunctionKey_NullListener) {
    listener_adapter_->listener_ = nullptr;
    listener_adapter_->SendFunctionKey(key_adapter_);
    SUCCEED();
  }

  TEST_F(IMFTextListenerAdapterImplTest, SetKeyboardStatus_NullListener) {
    listener_adapter_->listener_ = nullptr;
    listener_adapter_->SetKeyboardStatus(true);
    SUCCEED();
  }

  TEST_F(IMFTextListenerAdapterImplTest, MoveCursor_NullListener) {
    listener_adapter_->listener_ = nullptr;
    listener_adapter_->MoveCursor(IMFAdapterDirection::UP);
    SUCCEED();
  }

  TEST_F(IMFTextListenerAdapterImplTest, HandleSetSelection_NullListener) {
    listener_adapter_->listener_ = nullptr;
    listener_adapter_->HandleSetSelection(0, 10);
    SUCCEED();
  }

  TEST_F(IMFTextListenerAdapterImplTest, HandleExtendAction_NullListener) {
    listener_adapter_->listener_ = nullptr;
    listener_adapter_->HandleExtendAction(0);
    SUCCEED();
  }

  TEST_F(IMFTextListenerAdapterImplTest, HandleSelect_NullListener) {
    listener_adapter_->listener_ = nullptr;
    listener_adapter_->HandleSelect(1, 2);
    SUCCEED();
  }

  TEST_F(IMFTextListenerAdapterImplTest, GetTextIndexAtCursor_NullListener) {
    listener_adapter_->listener_ = nullptr;
    int32_t result = listener_adapter_->GetTextIndexAtCursor();
    EXPECT_EQ(result, -1);
  }
}  // namespace OHOS::NWeb
