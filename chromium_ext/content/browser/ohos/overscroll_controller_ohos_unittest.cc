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
#include "content/browser/ohos/overscroll_controller_ohos.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "arkweb/chromium_ext/ui/ohos/overscroll_refresh.h"
#include "arkweb/chromium_ext/ui/ohos/overscroll_refresh_handler.h"
#include "base/command_line.h"
#include "base/test/task_environment.h"
#include "base/time/time.h"
#include "cc/input/overscroll_behavior.h"
#include "content/public/common/content_switches.h"
#include "third_party/blink/public/common/input/web_gesture_event.h"
#include "ui/events/blink/did_overscroll_params.h"

namespace ui {

// OverscrollRefresh only declares OnOverscrolled / Reset / IsActive /
// IsAwaitingScrollUpdateAck as virtual, so a test double can replace just
// those. The remaining entry points (OnScrollBegin, OnScrollEnd,
// WillHandleScrollUpdate, ReleaseWithoutActivation, OnFrameUpdated,
// DidStopRefresh) are exercised through their real implementations, which is
// also what the controller calls in production.
class MockOverscrollRefresh : public OverscrollRefresh {
 public:
  MockOverscrollRefresh(ui::OverscrollRefreshHandler* handler, float edge_width)
      : OverscrollRefresh(handler, edge_width) {}
  MOCK_METHOD(void,
              OnOverscrolled,
              (const cc::OverscrollBehavior&),
              (override));
  MOCK_METHOD(bool, IsAwaitingScrollUpdateAck, (), (const, override));
  MOCK_METHOD(void, Reset, (), (override));
  MOCK_METHOD(bool, IsActive, (), (const, override));
};

class MockOverscrollRefreshHandler : public OverscrollRefreshHandler {
 public:
  ~MockOverscrollRefreshHandler() override = default;
  MOCK_METHOD(bool, PullToRefreshAction, (ui::PullToRefreshAction), (override));
  MOCK_METHOD(void, PullToRefreshUpdate, (float, float), (override));
};
}  // namespace ui

namespace content {
class TestableOverscrollControllerOHOS : public OverscrollControllerOHOS {
 public:
  explicit TestableOverscrollControllerOHOS(
      ui::OverscrollRefreshHandler* handler)
      : OverscrollControllerOHOS(handler) {}

  void SetRefreshEffectForTesting(
      std::unique_ptr<ui::OverscrollRefresh> effect) {
    refresh_effect_ = std::move(effect);
  }

  // NOTE: do not shadow WillHandleGestureEvent / DidStopRefresh /
  // OnFrameMetadataUpdated here. Shadowing them (non-virtual) makes every test
  // exercise this re-implementation instead of the production code, leaving
  // the real branches permanently uncovered.
  bool IsEnabled() const { return enabled_; }
  bool HasRefreshEffect() const { return refresh_effect_ != nullptr; }
  ui::OverscrollRefresh* GetRefreshEffect() const {
    return refresh_effect_.get();
  }

  using OverscrollControllerOHOS::enabled_;
  using OverscrollControllerOHOS::OnOverscrolled;
  using OverscrollControllerOHOS::refresh_effect_;
};

class OverscrollControllerOHOSTest : public ::testing::Test {
 protected:
  void SetUp() override {
    mock_handler_ = new ui::MockOverscrollRefreshHandler();
    handler_ = std::unique_ptr<ui::MockOverscrollRefreshHandler>(mock_handler_);
    controller_ =
        std::make_unique<TestableOverscrollControllerOHOS>(mock_handler_);
  }

  void TearDown() override {
    controller_.reset();
    handler_.reset();
  }

  // Injects a test double that can force IsActive()/IsAwaitingScrollUpdateAck()
  // and observe OnOverscrolled()/Reset().
  ui::MockOverscrollRefresh* SetupMockRefreshEffect() {
    auto mock_refresh =
        std::make_unique<ui::MockOverscrollRefresh>(mock_handler_, EdgeWidth());
    ui::MockOverscrollRefresh* mock_refresh_ptr = mock_refresh.get();
    controller_->SetRefreshEffectForTesting(std::move(mock_refresh));
    controller_->Enable();
    return mock_refresh_ptr;
  }

  // Injects the real effect so the non-virtual entry points run their
  // production implementations.
  ui::OverscrollRefresh* SetupRealRefreshEffect() {
    auto refresh =
        std::make_unique<ui::OverscrollRefresh>(mock_handler_, EdgeWidth());
    ui::OverscrollRefresh* refresh_ptr = refresh.get();
    controller_->SetRefreshEffectForTesting(std::move(refresh));
    controller_->Enable();
    return refresh_ptr;
  }

  static float EdgeWidth() {
    return static_cast<float>(
        ui::OverscrollRefresh::kDefaultNavigationEdgeWidth);
  }

  static cc::OverscrollBehavior AutoBehavior() {
    cc::OverscrollBehavior behavior;
    behavior.x = cc::OverscrollBehavior::Type::kAuto;
    behavior.y = cc::OverscrollBehavior::Type::kAuto;
    return behavior;
  }

  // The production WillHandleGestureEvent() bails out unless the event comes
  // from a touchscreen, so every event that is meant to reach the switch must
  // carry that source device.
  static blink::WebGestureEvent MakeTouchEvent(
      blink::WebInputEvent::Type type) {
    blink::WebGestureEvent event(type, 0, base::TimeTicks());
    event.SetSourceDevice(blink::WebGestureDevice::kTouchscreen);
    return event;
  }

  // Drives a real effect into the ENABLED state: scroll down from the top of
  // the page, then acknowledge an overscroll that the handler accepts.
  void ActivateRealEffect(ui::OverscrollRefresh* effect) {
    effect->OnFrameUpdated(gfx::SizeF(1000.0f, 1000.0f),
                           gfx::PointF(0.0f, 0.0f), false);
    effect->OnScrollBegin(gfx::PointF(100.0f, 200.0f));
    effect->WillHandleScrollUpdate(gfx::Vector2dF(0.0f, 10.0f));
    EXPECT_CALL(*mock_handler_,
                PullToRefreshAction(ui::PullToRefreshAction::PULL_START))
        .WillOnce(testing::Return(true));
    effect->OnOverscrolled(AutoBehavior());
  }

  // TaskEnvironment is declared first so it outlives the controller and the
  // refresh effect, both of which own timers.
  base::test::TaskEnvironment task_environment_;
  ui::MockOverscrollRefreshHandler* mock_handler_;
  std::unique_ptr<ui::MockOverscrollRefreshHandler> handler_;
  std::unique_ptr<TestableOverscrollControllerOHOS> controller_;
};

TEST_F(OverscrollControllerOHOSTest, WillHandleGestureEvent_Disable) {
  controller_->Disable();
  blink::WebGestureEvent event =
      MakeTouchEvent(blink::WebInputEvent::Type::kGestureScrollUpdate);
  EXPECT_FALSE(controller_->WillHandleGestureEvent(event));
}

TEST_F(OverscrollControllerOHOSTest, WillHandleGestureEvent_NoRefreshEffect) {
  controller_->Enable();
  blink::WebGestureEvent event =
      MakeTouchEvent(blink::WebInputEvent::Type::kGestureScrollUpdate);
  EXPECT_FALSE(controller_->WillHandleGestureEvent(event));
}

TEST_F(OverscrollControllerOHOSTest, WillHandleGestureEvent_ScrollBegin) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  blink::WebGestureEvent event =
      MakeTouchEvent(blink::WebInputEvent::Type::kGestureScrollBegin);
  event.SetPositionInWidget(gfx::PointF(100, 200));
  EXPECT_FALSE(controller_->WillHandleGestureEvent(event));
  // The real OnScrollBegin() arms the effect.
  EXPECT_TRUE(refresh_ptr->IsAwaitingScrollUpdateAck());
}

TEST_F(OverscrollControllerOHOSTest,
       WillHandleGestureEvent_Enabled_ScrollUpdate_Handled) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  ActivateRealEffect(refresh_ptr);
  ASSERT_TRUE(refresh_ptr->IsActive());

  blink::WebGestureEvent update_event =
      MakeTouchEvent(blink::WebInputEvent::Type::kGestureScrollUpdate);
  update_event.data.scroll_update.delta_x = 10.0f;
  update_event.data.scroll_update.delta_y = 5.0f;
  // kPullFrictionCoff (0.6) scales the delta before it reaches the handler.
  EXPECT_CALL(*mock_handler_,
              PullToRefreshUpdate(testing::FloatNear(6.0f, 0.001f),
                                  testing::FloatNear(3.0f, 0.001f)))
      .Times(1);
  EXPECT_TRUE(controller_->WillHandleGestureEvent(update_event));
}

TEST_F(OverscrollControllerOHOSTest,
       WillHandleGestureEvent_Enabled_ScrollUpdate_NotHandled) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  ASSERT_FALSE(refresh_ptr->IsActive());
  blink::WebGestureEvent event =
      MakeTouchEvent(blink::WebInputEvent::Type::kGestureScrollUpdate);
  event.data.scroll_update.delta_x = 10.0f;
  event.data.scroll_update.delta_y = 5.0f;
  EXPECT_FALSE(controller_->WillHandleGestureEvent(event));
}

TEST_F(OverscrollControllerOHOSTest, WillHandleGestureEvent_ScrollEnd) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  blink::WebGestureEvent begin_event =
      MakeTouchEvent(blink::WebInputEvent::Type::kGestureScrollBegin);
  begin_event.SetPositionInWidget(gfx::PointF(100, 200));
  EXPECT_FALSE(controller_->WillHandleGestureEvent(begin_event));
  ASSERT_TRUE(refresh_ptr->IsAwaitingScrollUpdateAck());

  blink::WebGestureEvent end_event =
      MakeTouchEvent(blink::WebInputEvent::Type::kGestureScrollEnd);
  EXPECT_FALSE(controller_->WillHandleGestureEvent(end_event));
  // The real OnScrollEnd() releases the pending state.
  EXPECT_FALSE(refresh_ptr->IsAwaitingScrollUpdateAck());
  EXPECT_FALSE(refresh_ptr->IsActive());
}

TEST_F(OverscrollControllerOHOSTest,
       WillHandleGestureEvent_FlingStart_NotActive) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_CALL(*mock_refresh_ptr, IsActive()).WillOnce(testing::Return(false));
  blink::WebGestureEvent event =
      MakeTouchEvent(blink::WebInputEvent::Type::kGestureFlingStart);
  event.data.fling_start.velocity_x = 100.0f;
  event.data.fling_start.velocity_y = 50.0f;
  EXPECT_FALSE(controller_->WillHandleGestureEvent(event));
  // An inactive effect must leave the fling velocity untouched.
  EXPECT_FLOAT_EQ(event.data.fling_start.velocity_x, 100.0f);
  EXPECT_FLOAT_EQ(event.data.fling_start.velocity_y, 50.0f);
}

TEST_F(OverscrollControllerOHOSTest, WillHandleGestureEvent_FlingStart_Active) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_CALL(*mock_refresh_ptr, IsActive()).WillOnce(testing::Return(true));
  blink::WebGestureEvent event =
      MakeTouchEvent(blink::WebInputEvent::Type::kGestureFlingStart);
  event.data.fling_start.velocity_x = 100.0f;
  event.data.fling_start.velocity_y = 50.0f;
  EXPECT_FALSE(controller_->WillHandleGestureEvent(event));
  // The controller truncates the fling velocity to suppress it.
  EXPECT_FLOAT_EQ(event.data.fling_start.velocity_x, .01f);
  EXPECT_FLOAT_EQ(event.data.fling_start.velocity_y, .01f);
}

TEST_F(OverscrollControllerOHOSTest, WillHandleGestureEvent_PinchBegin) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  blink::WebGestureEvent begin_event =
      MakeTouchEvent(blink::WebInputEvent::Type::kGestureScrollBegin);
  begin_event.SetPositionInWidget(gfx::PointF(100, 200));
  EXPECT_FALSE(controller_->WillHandleGestureEvent(begin_event));
  ASSERT_TRUE(refresh_ptr->IsAwaitingScrollUpdateAck());

  blink::WebGestureEvent pinch_event =
      MakeTouchEvent(blink::WebInputEvent::Type::kGesturePinchBegin);
  EXPECT_FALSE(controller_->WillHandleGestureEvent(pinch_event));
  // ReleaseWithoutActivation() drops the pending refresh.
  EXPECT_FALSE(refresh_ptr->IsAwaitingScrollUpdateAck());
}

TEST_F(OverscrollControllerOHOSTest, WillHandleGestureEvent_OtherGesture) {
  controller_->Enable();
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  blink::WebGestureEvent event =
      MakeTouchEvent(blink::WebInputEvent::Type::kGestureTap);
  EXPECT_FALSE(controller_->WillHandleGestureEvent(event));
  EXPECT_FALSE(refresh_ptr->IsAwaitingScrollUpdateAck());
}

// Non-touchscreen events must be ignored before the switch is reached.
TEST_F(OverscrollControllerOHOSTest, WillHandleGestureEvent_NonTouchscreen) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  blink::WebGestureEvent event(blink::WebInputEvent::Type::kGestureScrollBegin,
                               0, base::TimeTicks());
  event.SetSourceDevice(blink::WebGestureDevice::kTouchpad);
  event.SetPositionInWidget(gfx::PointF(100, 200));
  EXPECT_FALSE(controller_->WillHandleGestureEvent(event));
  // OnScrollBegin() must not have run.
  EXPECT_FALSE(refresh_ptr->IsAwaitingScrollUpdateAck());
}

TEST_F(OverscrollControllerOHOSTest, DidStopRefresh_EnabledWithRefreshEffect) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  EXPECT_NO_FATAL_FAILURE(controller_->DidStopRefresh());
  EXPECT_FALSE(refresh_ptr->IsActive());
}

TEST_F(OverscrollControllerOHOSTest,
       DidStopRefresh_EnabledWithoutRefreshEffect) {
  controller_->Enable();
  EXPECT_NO_FATAL_FAILURE(controller_->DidStopRefresh());
}

TEST_F(OverscrollControllerOHOSTest, DidStopRefresh_DisabledWithRefreshEffect) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  EXPECT_NO_FATAL_FAILURE(controller_->Disable());
  EXPECT_NO_FATAL_FAILURE(controller_->DidStopRefresh());
  EXPECT_FALSE(refresh_ptr->IsActive());
}

TEST_F(OverscrollControllerOHOSTest,
       DidStopRefresh_DisabledWithoutRefreshEffect) {
  controller_->Disable();
  EXPECT_NO_FATAL_FAILURE(controller_->DidStopRefresh());
}

TEST_F(OverscrollControllerOHOSTest, DidStopRefresh_MultipleCalls) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  EXPECT_NO_FATAL_FAILURE(controller_->DidStopRefresh());
  EXPECT_NO_FATAL_FAILURE(controller_->DidStopRefresh());
  EXPECT_FALSE(refresh_ptr->IsActive());
}

TEST_F(OverscrollControllerOHOSTest, OnOverscrolled_Disabled) {
  controller_->Disable();
  ui::DidOverscrollParams params;
  params.overscroll_behavior = AutoBehavior();
  EXPECT_NO_FATAL_FAILURE(controller_->OnOverscrolled(params));
}

TEST_F(OverscrollControllerOHOSTest,
       OnOverscrolled_EnabledWithoutRefreshEffect) {
  controller_->Enable();
  ui::DidOverscrollParams params;
  params.overscroll_behavior = AutoBehavior();
  EXPECT_NO_FATAL_FAILURE(controller_->OnOverscrolled(params));
}

TEST_F(OverscrollControllerOHOSTest,
       OnOverscrolled_EnabledWithRefreshEffect_Active) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_CALL(*mock_refresh_ptr, IsActive()).WillOnce(testing::Return(true));
  EXPECT_CALL(*mock_refresh_ptr, OnOverscrolled(testing::_)).Times(1);
  ui::DidOverscrollParams params;
  params.overscroll_behavior = AutoBehavior();
  EXPECT_NO_FATAL_FAILURE(controller_->OnOverscrolled(params));
}

TEST_F(OverscrollControllerOHOSTest,
       OnOverscrolled_EnabledWithRefreshEffect_AwaitingAck) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_CALL(*mock_refresh_ptr, IsActive()).WillOnce(testing::Return(false));
  EXPECT_CALL(*mock_refresh_ptr, IsAwaitingScrollUpdateAck())
      .WillOnce(testing::Return(true));
  EXPECT_CALL(*mock_refresh_ptr, OnOverscrolled(testing::_)).Times(1);
  ui::DidOverscrollParams params;
  params.overscroll_behavior = AutoBehavior();
  EXPECT_NO_FATAL_FAILURE(controller_->OnOverscrolled(params));
}

TEST_F(OverscrollControllerOHOSTest,
       OnOverscrolled_EnabledWithRefreshEffect_NotActive_ProcessBehavior) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_CALL(*mock_refresh_ptr, IsActive()).WillOnce(testing::Return(false));
  EXPECT_CALL(*mock_refresh_ptr, IsAwaitingScrollUpdateAck())
      .WillOnce(testing::Return(false));
  EXPECT_CALL(*mock_refresh_ptr, OnOverscrolled(testing::_)).Times(1);
  ui::DidOverscrollParams params;
  params.overscroll_behavior = AutoBehavior();
  params.accumulated_overscroll = gfx::Vector2dF(10.0f, 20.0f);
  params.latest_overscroll_delta = gfx::Vector2dF(1.0f, 2.0f);
  params.current_fling_velocity = gfx::Vector2dF(5.0f, 10.0f);
  EXPECT_NO_FATAL_FAILURE(controller_->OnOverscrolled(params));
}

TEST_F(OverscrollControllerOHOSTest, OnOverscrolled_BehaviorXNone) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_CALL(*mock_refresh_ptr, IsActive()).WillOnce(testing::Return(false));
  EXPECT_CALL(*mock_refresh_ptr, IsAwaitingScrollUpdateAck())
      .WillOnce(testing::Return(false));
  EXPECT_CALL(*mock_refresh_ptr, OnOverscrolled(testing::_)).Times(1);
  ui::DidOverscrollParams params;
  cc::OverscrollBehavior behavior;
  behavior.x = cc::OverscrollBehavior::Type::kNone;
  behavior.y = cc::OverscrollBehavior::Type::kAuto;
  params.overscroll_behavior = behavior;
  params.accumulated_overscroll = gfx::Vector2dF(10.0f, 20.0f);
  params.latest_overscroll_delta = gfx::Vector2dF(1.0f, 2.0f);
  params.current_fling_velocity = gfx::Vector2dF(5.0f, 10.0f);
  EXPECT_NO_FATAL_FAILURE(controller_->OnOverscrolled(params));
}

TEST_F(OverscrollControllerOHOSTest, OnOverscrolled_BehaviorYNone) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_CALL(*mock_refresh_ptr, IsActive()).WillOnce(testing::Return(false));
  EXPECT_CALL(*mock_refresh_ptr, IsAwaitingScrollUpdateAck())
      .WillOnce(testing::Return(false));
  EXPECT_CALL(*mock_refresh_ptr, OnOverscrolled(testing::_)).Times(1);
  ui::DidOverscrollParams params;
  cc::OverscrollBehavior behavior;
  behavior.x = cc::OverscrollBehavior::Type::kAuto;
  behavior.y = cc::OverscrollBehavior::Type::kNone;
  params.overscroll_behavior = behavior;
  params.accumulated_overscroll = gfx::Vector2dF(10.0f, 20.0f);
  params.latest_overscroll_delta = gfx::Vector2dF(1.0f, 2.0f);
  params.current_fling_velocity = gfx::Vector2dF(5.0f, 10.0f);
  EXPECT_NO_FATAL_FAILURE(controller_->OnOverscrolled(params));
}

TEST_F(OverscrollControllerOHOSTest, OnOverscrolled_BothBehaviorNone) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_CALL(*mock_refresh_ptr, IsActive()).WillOnce(testing::Return(false));
  EXPECT_CALL(*mock_refresh_ptr, IsAwaitingScrollUpdateAck())
      .WillOnce(testing::Return(false));
  EXPECT_CALL(*mock_refresh_ptr, OnOverscrolled(testing::_)).Times(1);
  ui::DidOverscrollParams params;
  cc::OverscrollBehavior behavior;
  behavior.x = cc::OverscrollBehavior::Type::kNone;
  behavior.y = cc::OverscrollBehavior::Type::kNone;
  params.overscroll_behavior = behavior;
  params.accumulated_overscroll = gfx::Vector2dF(10.0f, 20.0f);
  params.latest_overscroll_delta = gfx::Vector2dF(1.0f, 2.0f);
  params.current_fling_velocity = gfx::Vector2dF(5.0f, 10.0f);
  EXPECT_NO_FATAL_FAILURE(controller_->OnOverscrolled(params));
}

TEST_F(OverscrollControllerOHOSTest, Disable_WhenAlreadyDisabled) {
  EXPECT_TRUE(controller_->IsEnabled());
  EXPECT_NO_FATAL_FAILURE(controller_->Disable());
  EXPECT_FALSE(controller_->IsEnabled());
  EXPECT_NO_FATAL_FAILURE(controller_->Disable());
  EXPECT_FALSE(controller_->IsEnabled());
}

TEST_F(OverscrollControllerOHOSTest, Disable_WhenEnabledWithoutRefreshEffect) {
  EXPECT_TRUE(controller_->IsEnabled());
  EXPECT_FALSE(controller_->HasRefreshEffect());
  EXPECT_NO_FATAL_FAILURE(controller_->Disable());
  EXPECT_FALSE(controller_->IsEnabled());
}

TEST_F(OverscrollControllerOHOSTest, Disable_WhenEnabledWithRefreshEffect) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_TRUE(controller_->IsEnabled());
  EXPECT_TRUE(controller_->HasRefreshEffect());
  EXPECT_CALL(*mock_refresh_ptr, Reset()).Times(1);
  EXPECT_NO_FATAL_FAILURE(controller_->Disable());
  EXPECT_FALSE(controller_->IsEnabled());
}

TEST_F(OverscrollControllerOHOSTest, Disable_ToggleEnableDisable) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_TRUE(controller_->IsEnabled());
  EXPECT_CALL(*mock_refresh_ptr, Reset()).Times(1);
  EXPECT_NO_FATAL_FAILURE(controller_->Disable());
  EXPECT_FALSE(controller_->IsEnabled());
  controller_->Enable();
  EXPECT_TRUE(controller_->IsEnabled());
  testing::Mock::VerifyAndClearExpectations(mock_refresh_ptr);
  EXPECT_CALL(*mock_refresh_ptr, Reset()).Times(1);
  EXPECT_NO_FATAL_FAILURE(controller_->Disable());
  EXPECT_FALSE(controller_->IsEnabled());
}

TEST_F(OverscrollControllerOHOSTest, Disable_ChecksEnabledFlagBeforeReset) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_TRUE(controller_->IsEnabled());
  EXPECT_CALL(*mock_refresh_ptr, Reset()).Times(1);
  EXPECT_NO_FATAL_FAILURE(controller_->Disable());
  EXPECT_FALSE(controller_->IsEnabled());
  testing::Mock::VerifyAndClearExpectations(mock_refresh_ptr);
  EXPECT_CALL(*mock_refresh_ptr, Reset()).Times(0);
  EXPECT_NO_FATAL_FAILURE(controller_->Disable());
  EXPECT_FALSE(controller_->IsEnabled());
}

TEST_F(OverscrollControllerOHOSTest, Disable_WithNullRefreshEffect) {
  auto controller2 =
      std::make_unique<TestableOverscrollControllerOHOS>(mock_handler_);
  EXPECT_NO_FATAL_FAILURE(controller2->Enable());
  EXPECT_TRUE(controller2->IsEnabled());
  EXPECT_NO_FATAL_FAILURE(controller2->Disable());
  EXPECT_FALSE(controller2->IsEnabled());
}

TEST_F(OverscrollControllerOHOSTest, OnGestureEventAck_Disabled) {
  controller_->Disable();
  EXPECT_FALSE(controller_->IsEnabled());
  blink::WebGestureEvent scroll_end_event(
      blink::WebInputEvent::Type::kGestureScrollEnd, 0, base::TimeTicks());
  EXPECT_NO_FATAL_FAILURE(controller_->OnGestureEventAck(
      scroll_end_event, blink::mojom::InputEventResultState::kConsumed));
}

TEST_F(OverscrollControllerOHOSTest,
       OnGestureEventAck_GestureScrollEnd_Enabled) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_TRUE(controller_->IsEnabled());
  EXPECT_TRUE(controller_->HasRefreshEffect());
  blink::WebGestureEvent scroll_end_event(
      blink::WebInputEvent::Type::kGestureScrollEnd, 0, base::TimeTicks());
  EXPECT_CALL(*mock_refresh_ptr, OnOverscrolled(testing::_)).Times(1);
  EXPECT_NO_FATAL_FAILURE(controller_->OnGestureEventAck(
      scroll_end_event, blink::mojom::InputEventResultState::kConsumed));
}

TEST_F(OverscrollControllerOHOSTest,
       OnGestureEventAck_GestureFlingStart_Enabled) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_TRUE(controller_->IsEnabled());
  EXPECT_TRUE(controller_->HasRefreshEffect());
  blink::WebGestureEvent fling_start_event(
      blink::WebInputEvent::Type::kGestureFlingStart, 0, base::TimeTicks());
  EXPECT_CALL(*mock_refresh_ptr, OnOverscrolled(testing::_)).Times(1);
  EXPECT_NO_FATAL_FAILURE(controller_->OnGestureEventAck(
      fling_start_event, blink::mojom::InputEventResultState::kConsumed));
}

TEST_F(OverscrollControllerOHOSTest,
       OnGestureEventAck_GestureScrollUpdate_NotAwaitingAck) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_CALL(*mock_refresh_ptr, IsAwaitingScrollUpdateAck())
      .WillOnce(testing::Return(false));
  blink::WebGestureEvent scroll_update_event(
      blink::WebInputEvent::Type::kGestureScrollUpdate, 0, base::TimeTicks());
  EXPECT_NO_FATAL_FAILURE(controller_->OnGestureEventAck(
      scroll_update_event, blink::mojom::InputEventResultState::kConsumed));
}

TEST_F(OverscrollControllerOHOSTest,
       OnGestureEventAck_GestureScrollUpdate_AwaitingAck_Consumed) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_CALL(*mock_refresh_ptr, IsAwaitingScrollUpdateAck())
      .WillOnce(testing::Return(true));
  EXPECT_CALL(*mock_refresh_ptr, Reset()).Times(1);
  blink::WebGestureEvent scroll_update_event(
      blink::WebInputEvent::Type::kGestureScrollUpdate, 0, base::TimeTicks());
  EXPECT_NO_FATAL_FAILURE(controller_->OnGestureEventAck(
      scroll_update_event, blink::mojom::InputEventResultState::kConsumed));
}

TEST_F(OverscrollControllerOHOSTest,
       OnGestureEventAck_GestureScrollUpdate_AwaitingAck_NotConsumed) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_CALL(*mock_refresh_ptr, IsAwaitingScrollUpdateAck())
      .WillOnce(testing::Return(true));
  EXPECT_CALL(*mock_refresh_ptr, Reset()).Times(0);
  blink::WebGestureEvent scroll_update_event(
      blink::WebInputEvent::Type::kGestureScrollUpdate, 0, base::TimeTicks());
  EXPECT_NO_FATAL_FAILURE(controller_->OnGestureEventAck(
      scroll_update_event, blink::mojom::InputEventResultState::kNotConsumed));
}

TEST_F(OverscrollControllerOHOSTest, OnGestureEventAck_OtherGestureEvent) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  EXPECT_CALL(*mock_refresh_ptr, IsAwaitingScrollUpdateAck()).Times(0);
  blink::WebGestureEvent tap_event(blink::WebInputEvent::Type::kGestureTap, 0,
                                   base::TimeTicks());
  EXPECT_NO_FATAL_FAILURE(controller_->OnGestureEventAck(
      tap_event, blink::mojom::InputEventResultState::kConsumed));
}

TEST_F(OverscrollControllerOHOSTest,
       OnGestureEventAck_EnabledWithoutRefreshEffect) {
  controller_->Enable();
  EXPECT_TRUE(controller_->IsEnabled());
  EXPECT_FALSE(controller_->HasRefreshEffect());
  blink::WebGestureEvent scroll_end_event(
      blink::WebInputEvent::Type::kGestureScrollEnd, 0, base::TimeTicks());
  EXPECT_NO_FATAL_FAILURE(controller_->OnGestureEventAck(
      scroll_end_event, blink::mojom::InputEventResultState::kConsumed));
}

TEST_F(OverscrollControllerOHOSTest,
       OnGestureEventAck_CompleteSequence_ScrollUpdate) {
  ui::MockOverscrollRefresh* mock_refresh_ptr = SetupMockRefreshEffect();
  blink::WebGestureEvent scroll_update_event(
      blink::WebInputEvent::Type::kGestureScrollUpdate, 0, base::TimeTicks());
  EXPECT_CALL(*mock_refresh_ptr, IsAwaitingScrollUpdateAck())
      .WillOnce(testing::Return(true));
  EXPECT_CALL(*mock_refresh_ptr, Reset()).Times(1);
  EXPECT_NO_FATAL_FAILURE(controller_->OnGestureEventAck(
      scroll_update_event, blink::mojom::InputEventResultState::kConsumed));
  testing::Mock::VerifyAndClearExpectations(mock_refresh_ptr);
  EXPECT_CALL(*mock_refresh_ptr, IsAwaitingScrollUpdateAck())
      .WillOnce(testing::Return(true));
  EXPECT_CALL(*mock_refresh_ptr, Reset()).Times(0);
  EXPECT_NO_FATAL_FAILURE(controller_->OnGestureEventAck(
      scroll_update_event, blink::mojom::InputEventResultState::kNotConsumed));
}

TEST_F(OverscrollControllerOHOSTest,
       OnFrameMetadataUpdated_WithoutRefreshEffect) {
  EXPECT_FALSE(controller_->HasRefreshEffect());
  EXPECT_NO_FATAL_FAILURE(controller_->OnFrameMetadataUpdated(
      1.0f, 2.0f, gfx::SizeF(100.0f, 200.0f), gfx::SizeF(300.0f, 400.0f),
      gfx::PointF(10.0f, 20.0f), false));
}

TEST_F(OverscrollControllerOHOSTest, OnFrameMetadataUpdated_WithRefreshEffect) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  EXPECT_TRUE(controller_->HasRefreshEffect());
  EXPECT_NO_FATAL_FAILURE(controller_->OnFrameMetadataUpdated(
      1.0f, 2.0f, gfx::SizeF(100.0f, 200.0f), gfx::SizeF(300.0f, 400.0f),
      gfx::PointF(10.0f, 20.0f), false));
  EXPECT_FALSE(refresh_ptr->IsActive());
  EXPECT_FALSE(refresh_ptr->IsAwaitingScrollUpdateAck());
}

// root_overflow_y_hidden must reach the effect: with overflow hidden the
// downward scroll is rejected, so no pull-to-refresh is ever started.
TEST_F(OverscrollControllerOHOSTest,
       OnFrameMetadataUpdated_OverflowHiddenBlocksPull) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  controller_->OnFrameMetadataUpdated(1.0f, 1.0f, gfx::SizeF(100.0f, 200.0f),
                                      gfx::SizeF(300.0f, 400.0f),
                                      gfx::PointF(0.0f, 0.0f), true);
  refresh_ptr->OnScrollBegin(gfx::PointF(100.0f, 200.0f));
  EXPECT_FALSE(
      refresh_ptr->WillHandleScrollUpdate(gfx::Vector2dF(0.0f, 10.0f)));
  EXPECT_CALL(*mock_handler_,
              PullToRefreshAction(ui::PullToRefreshAction::PULL_START))
      .Times(0);
  refresh_ptr->OnOverscrolled(AutoBehavior());
  EXPECT_FALSE(refresh_ptr->IsActive());
}

// A non-zero scroll offset marks the page as not scrolled to top, which also
// rejects the pull-to-refresh gesture.
TEST_F(OverscrollControllerOHOSTest,
       OnFrameMetadataUpdated_NonZeroOffsetBlocksPull) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  controller_->OnFrameMetadataUpdated(1.0f, 1.0f, gfx::SizeF(100.0f, 200.0f),
                                      gfx::SizeF(300.0f, 400.0f),
                                      gfx::PointF(0.0f, 20.0f), false);
  refresh_ptr->OnScrollBegin(gfx::PointF(100.0f, 200.0f));
  EXPECT_FALSE(
      refresh_ptr->WillHandleScrollUpdate(gfx::Vector2dF(0.0f, 10.0f)));
  EXPECT_CALL(*mock_handler_,
              PullToRefreshAction(ui::PullToRefreshAction::PULL_START))
      .Times(0);
  refresh_ptr->OnOverscrolled(AutoBehavior());
  EXPECT_FALSE(refresh_ptr->IsActive());
}

TEST_F(OverscrollControllerOHOSTest, OnFrameMetadataUpdated_ZeroScaleFactor) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  EXPECT_NO_FATAL_FAILURE(controller_->OnFrameMetadataUpdated(
      0.0f, 1.0f, gfx::SizeF(100.0f, 200.0f), gfx::SizeF(300.0f, 400.0f),
      gfx::PointF(10.0f, 20.0f), false));
  EXPECT_FALSE(refresh_ptr->IsActive());
}

TEST_F(OverscrollControllerOHOSTest,
       OnFrameMetadataUpdated_VerifyParametersPassedCorrectly) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  // page_scale_factor 1.5 scales both the viewport and the scroll offset.
  controller_->OnFrameMetadataUpdated(1.5f, 2.0f, gfx::SizeF(800.0f, 600.0f),
                                      gfx::SizeF(1000.0f, 800.0f),
                                      gfx::PointF(50.0f, 100.0f), true);
  // The scaled offset is non-zero, so the page is not at the top.
  refresh_ptr->OnScrollBegin(gfx::PointF(100.0f, 200.0f));
  EXPECT_FALSE(
      refresh_ptr->WillHandleScrollUpdate(gfx::Vector2dF(0.0f, 10.0f)));
  EXPECT_CALL(*mock_handler_,
              PullToRefreshAction(ui::PullToRefreshAction::PULL_START))
      .Times(0);
  refresh_ptr->OnOverscrolled(AutoBehavior());
  EXPECT_FALSE(refresh_ptr->IsActive());
}

TEST_F(OverscrollControllerOHOSTest, OnFrameMetadataUpdated_MultipleCalls) {
  ui::OverscrollRefresh* refresh_ptr = SetupRealRefreshEffect();
  controller_->OnFrameMetadataUpdated(1.0f, 1.0f, gfx::SizeF(100.0f, 200.0f),
                                      gfx::SizeF(300.0f, 400.0f),
                                      gfx::PointF(10.0f, 20.0f), false);
  EXPECT_FALSE(refresh_ptr->IsActive());
  controller_->OnFrameMetadataUpdated(3.0f, 2.0f, gfx::SizeF(100.0f, 200.0f),
                                      gfx::SizeF(500.0f, 600.0f),
                                      gfx::PointF(0.0f, 0.0f), false);
  EXPECT_FALSE(refresh_ptr->IsActive());
  // The last update put the page back at the top, so a downward scroll from
  // the top is accepted and can activate the effect.
  refresh_ptr->OnScrollBegin(gfx::PointF(100.0f, 200.0f));
  EXPECT_FALSE(
      refresh_ptr->WillHandleScrollUpdate(gfx::Vector2dF(0.0f, 10.0f)));
  EXPECT_CALL(*mock_handler_,
              PullToRefreshAction(ui::PullToRefreshAction::PULL_START))
      .WillOnce(testing::Return(true));
  refresh_ptr->OnOverscrolled(AutoBehavior());
  EXPECT_TRUE(refresh_ptr->IsActive());
}

TEST_F(OverscrollControllerOHOSTest, CreateRefreshEffect_WithoutSwitch) {
  base::CommandLine::ForCurrentProcess()->RemoveSwitch(
      switches::kEnableNwebExPullToRefresh);
  auto controller = std::make_unique<OverscrollControllerOHOS>(mock_handler_);
  ASSERT_NE(controller, nullptr);
}

TEST_F(OverscrollControllerOHOSTest, CreateRefreshEffect_WithSwitch) {
  base::CommandLine::ForCurrentProcess()->AppendSwitch(
      switches::kEnableNwebExPullToRefresh);
  auto controller = std::make_unique<OverscrollControllerOHOS>(mock_handler_);
  ASSERT_NE(controller, nullptr);
  base::CommandLine::ForCurrentProcess()->RemoveSwitch(
      switches::kEnableNwebExPullToRefresh);
}
}  // namespace content
