// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "device/gamepad/gamepad_standard_mappings.h"

#include "device/gamepad/gamepad_ohos_layout.h"
#include "device/gamepad/public/cpp/gamepad.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace device {
namespace {

GamepadStandardMappingFunction GetMapper(uint16_t vendor_id,
                                         uint16_t product_id) {
  return GetGamepadStandardMappingFunction(
      /*product_name=*/"", vendor_id, product_id,
      /*hid_specification_version=*/0, /*version_number=*/0,
      GAMEPAD_BUS_UNKNOWN);
}

TEST(GamepadStandardMappingsOhosTest, XboxControllerUsesXboxStyleMapper) {
  GamepadStandardMappingFunction mapper = GetMapper(0x045e, 0x028e);
  ASSERT_NE(mapper, nullptr);

  Gamepad input;
  input.buttons[kOhosButtonA] = GamepadButton(true, true, 1.0f);
  input.buttons[kOhosButtonB] = GamepadButton(false, true, 0.5f);
  input.buttons[kOhosButtonX] = GamepadButton(true, true, 1.0f);
  input.buttons[kOhosButtonY] = GamepadButton(false, false, 0.0f);
  input.axes[kOhosAxisLeftTrigger] = 0.0f;
  input.axes[kOhosAxisRightTrigger] = 1.0f;
  input.axes[kOhosAxisLeftStickX] = -0.5f;
  input.axes[kOhosAxisLeftStickY] = 0.25f;
  input.axes[kOhosAxisRightStickX] = 0.75f;
  input.axes[kOhosAxisRightStickY] = -0.75f;

  Gamepad mapped;
  mapper(input, &mapped);

  EXPECT_TRUE(mapped.buttons[BUTTON_INDEX_PRIMARY].pressed);
  EXPECT_FALSE(mapped.buttons[BUTTON_INDEX_SECONDARY].pressed);
  EXPECT_TRUE(mapped.buttons[BUTTON_INDEX_TERTIARY].pressed);
  EXPECT_FALSE(mapped.buttons[BUTTON_INDEX_QUATERNARY].pressed);
  EXPECT_FALSE(mapped.buttons[BUTTON_INDEX_LEFT_TRIGGER].pressed);
  EXPECT_FALSE(mapped.buttons[BUTTON_INDEX_LEFT_TRIGGER].touched);
  EXPECT_TRUE(mapped.buttons[BUTTON_INDEX_RIGHT_TRIGGER].pressed);
  EXPECT_FLOAT_EQ(mapped.buttons[BUTTON_INDEX_RIGHT_TRIGGER].value, 1.0f);
  EXPECT_FLOAT_EQ(mapped.axes[AXIS_INDEX_LEFT_STICK_X], -0.5f);
  EXPECT_FLOAT_EQ(mapped.axes[AXIS_INDEX_LEFT_STICK_Y], 0.25f);
  EXPECT_FLOAT_EQ(mapped.axes[AXIS_INDEX_RIGHT_STICK_X], 0.75f);
  EXPECT_FLOAT_EQ(mapped.axes[AXIS_INDEX_RIGHT_STICK_Y], -0.75f);
  EXPECT_EQ(mapped.buttons_length, BUTTON_INDEX_COUNT);
  EXPECT_EQ(mapped.axes_length, AXIS_INDEX_COUNT);
}

TEST(GamepadStandardMappingsOhosTest, NintendoControllerSwapsFaceButtons) {
  GamepadStandardMappingFunction mapper = GetMapper(0x057e, 0x2006);
  ASSERT_NE(mapper, nullptr);

  Gamepad input;
  input.buttons[kOhosButtonA] = GamepadButton(true, true, 1.0f);
  input.buttons[kOhosButtonB] = GamepadButton(false, false, 0.0f);
  input.buttons[kOhosButtonX] = GamepadButton(false, false, 0.0f);
  input.buttons[kOhosButtonY] = GamepadButton(true, true, 1.0f);

  Gamepad mapped;
  mapper(input, &mapped);

  // Nintendo layout swaps A/B and X/Y relative to the canonical order.
  EXPECT_FALSE(mapped.buttons[BUTTON_INDEX_PRIMARY].pressed);
  EXPECT_TRUE(mapped.buttons[BUTTON_INDEX_SECONDARY].pressed);
  EXPECT_TRUE(mapped.buttons[BUTTON_INDEX_TERTIARY].pressed);
  EXPECT_FALSE(mapped.buttons[BUTTON_INDEX_QUATERNARY].pressed);
}

TEST(GamepadStandardMappingsOhosTest, UnknownControllerHasNoMapper) {
  EXPECT_EQ(GetMapper(0x1234, 0x5678), nullptr);
}

TEST(GamepadStandardMappingsOhosTest, TriggerThresholdAndTouchedState) {
  GamepadStandardMappingFunction mapper = GetMapper(0x045e, 0x028e);
  ASSERT_NE(mapper, nullptr);

  Gamepad input;
  // Below the pressed threshold but above zero: touched but not pressed.
  input.axes[kOhosAxisLeftTrigger] = 0.1f;
  // Above the pressed threshold.
  input.axes[kOhosAxisRightTrigger] = 0.6f;

  Gamepad mapped;
  mapper(input, &mapped);

  EXPECT_FALSE(mapped.buttons[BUTTON_INDEX_LEFT_TRIGGER].pressed);
  EXPECT_TRUE(mapped.buttons[BUTTON_INDEX_LEFT_TRIGGER].touched);
  EXPECT_TRUE(mapped.buttons[BUTTON_INDEX_RIGHT_TRIGGER].pressed);
  EXPECT_TRUE(mapped.buttons[BUTTON_INDEX_RIGHT_TRIGGER].touched);
}

TEST(GamepadStandardMappingsOhosTest, DpadAndMetaButtonsAreMapped) {
  GamepadStandardMappingFunction mapper = GetMapper(0x045e, 0x028e);
  ASSERT_NE(mapper, nullptr);

  Gamepad input;
  input.buttons[kOhosButtonDpadUp] = GamepadButton(true, true, 1.0f);
  input.buttons[kOhosButtonDpadDown] = GamepadButton(false, false, 0.0f);
  input.buttons[kOhosButtonDpadLeft] = GamepadButton(true, true, 1.0f);
  input.buttons[kOhosButtonDpadRight] = GamepadButton(false, false, 0.0f);
  input.buttons[kOhosButtonMeta] = GamepadButton(true, true, 1.0f);
  input.buttons[kOhosButtonBackSelect] = GamepadButton(true, true, 1.0f);
  input.buttons[kOhosButtonStart] = GamepadButton(false, false, 0.0f);

  Gamepad mapped;
  mapper(input, &mapped);

  EXPECT_TRUE(mapped.buttons[BUTTON_INDEX_DPAD_UP].pressed);
  EXPECT_FALSE(mapped.buttons[BUTTON_INDEX_DPAD_DOWN].pressed);
  EXPECT_TRUE(mapped.buttons[BUTTON_INDEX_DPAD_LEFT].pressed);
  EXPECT_FALSE(mapped.buttons[BUTTON_INDEX_DPAD_RIGHT].pressed);
  EXPECT_TRUE(mapped.buttons[BUTTON_INDEX_META].pressed);
  EXPECT_TRUE(mapped.buttons[BUTTON_INDEX_BACK_SELECT].pressed);
  EXPECT_FALSE(mapped.buttons[BUTTON_INDEX_START].pressed);
}

}  // namespace
}  // namespace device
