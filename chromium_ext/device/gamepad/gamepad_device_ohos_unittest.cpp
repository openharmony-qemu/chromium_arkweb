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

#include "device/gamepad/gamepad_device_ohos.h"

#include "device/gamepad/gamepad_ohos_layout.h"
#include "device/gamepad/public/cpp/gamepad.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace device {
namespace {

TEST(GamepadDeviceOhosTest, ConstructorStoresDeviceIdentity) {
  GamepadDeviceOhos device(7, "Test Pad", 0x1234, 0x5678);

  EXPECT_EQ(device.GetName(), "Test Pad");
  EXPECT_EQ(device.GetVendorId(), 0x1234);
  EXPECT_EQ(device.GetProductId(), 0x5678);
  EXPECT_FALSE(device.IsEmpty());
  EXPECT_EQ(device.GetButtonsLength(), 0u);
  EXPECT_EQ(device.GetAxesLength(), 0u);
}

TEST(GamepadDeviceOhosTest, UpdateButtonStateGrowsLength) {
  GamepadDeviceOhos device(1, "Pad", 0, 0);

  device.UpdateButtonState(kOhosButtonA, true, 1.0f);
  EXPECT_EQ(device.GetButtonsLength(),
            static_cast<size_t>(kOhosButtonA) + 1);

  device.UpdateButtonState(kOhosButtonDpadRight, true, 1.0f);
  EXPECT_EQ(device.GetButtonsLength(),
            static_cast<size_t>(kOhosButtonDpadRight) + 1);

  // Updating an earlier button does not shrink the length.
  device.UpdateButtonState(kOhosButtonB, false, 0.0f);
  EXPECT_EQ(device.GetButtonsLength(),
            static_cast<size_t>(kOhosButtonDpadRight) + 1);
}

TEST(GamepadDeviceOhosTest, UpdateButtonStateIgnoresOutOfRangeCodes) {
  GamepadDeviceOhos device(1, "Pad", 0, 0);

  device.UpdateButtonState(-1, true, 1.0f);
  device.UpdateButtonState(static_cast<int>(Gamepad::kButtonsLengthCap), true,
                           1.0f);
  EXPECT_EQ(device.GetButtonsLength(), 0u);
}

TEST(GamepadDeviceOhosTest, UpdateAxisStateStoresSticksAndTriggers) {
  GamepadDeviceOhos device(1, "Pad", 0, 0);

  device.UpdateAxisState(kOhosAxisLeftStickX, -0.5f, 0.25f);
  device.UpdateAxisState(kOhosAxisRightStickX, 0.75f, -0.75f);
  device.UpdateAxisState(kOhosAxisLeftTrigger, 0.5f, 0.0f);
  device.UpdateAxisState(kOhosAxisRightTrigger, 1.0f, 0.0f);
  EXPECT_EQ(device.GetAxesLength(), kOhosRawAxesLength);

  Gamepad pad;
  device.ReadPadState(&pad);
  EXPECT_FLOAT_EQ(pad.axes[kOhosAxisLeftStickX], -0.5f);
  EXPECT_FLOAT_EQ(pad.axes[kOhosAxisLeftStickY], 0.25f);
  EXPECT_FLOAT_EQ(pad.axes[kOhosAxisRightStickX], 0.75f);
  EXPECT_FLOAT_EQ(pad.axes[kOhosAxisRightStickY], -0.75f);
  EXPECT_FLOAT_EQ(pad.axes[kOhosAxisLeftTrigger], 0.5f);
  EXPECT_FLOAT_EQ(pad.axes[kOhosAxisRightTrigger], 1.0f);
}

TEST(GamepadDeviceOhosTest, UpdateAxisStateIgnoresUnknownAxis) {
  GamepadDeviceOhos device(1, "Pad", 0, 0);

  device.UpdateAxisState(/*axis_type=*/99, 1.0f, 1.0f);
  EXPECT_EQ(device.GetAxesLength(), 0u);
}

TEST(GamepadDeviceOhosTest, ReadPadStateHandlesNullPointer) {
  GamepadDeviceOhos device(1, "Pad", 0, 0);

  // Must not crash.
  device.ReadPadState(nullptr);
}

TEST(GamepadDeviceOhosTest, ReadPadStateCopiesButtonsAndAxes) {
  GamepadDeviceOhos device(1, "Pad", 0, 0);
  device.UpdateButtonState(kOhosButtonA, true, 1.0f);
  device.UpdateButtonState(kOhosButtonB, false, 0.0f);
  device.UpdateAxisState(kOhosAxisLeftStickX, 0.5f, -0.5f);

  Gamepad pad;
  device.ReadPadState(&pad);

  EXPECT_TRUE(pad.connected);
  EXPECT_EQ(pad.buttons_length,
            static_cast<unsigned>(kOhosButtonB) + 1);
  EXPECT_EQ(pad.axes_length, kOhosRawAxesLength);
  EXPECT_TRUE(pad.buttons[kOhosButtonA].pressed);
  EXPECT_FLOAT_EQ(pad.buttons[kOhosButtonA].value, 1.0f);
  EXPECT_FALSE(pad.buttons[kOhosButtonB].pressed);
  EXPECT_FLOAT_EQ(pad.axes[kOhosAxisLeftStickX], 0.5f);
  EXPECT_FLOAT_EQ(pad.axes[kOhosAxisLeftStickY], -0.5f);
}

TEST(GamepadDeviceOhosTest, ShutdownMarksDeviceEmpty) {
  GamepadDeviceOhos device(1, "Pad", 0, 0);
  EXPECT_FALSE(device.IsEmpty());

  device.Shutdown();
  EXPECT_TRUE(device.IsEmpty());

  Gamepad pad;
  device.ReadPadState(&pad);
  EXPECT_FALSE(pad.connected);
}

TEST(GamepadDeviceOhosTest, GetWeakPtrReturnsValidPointer) {
  GamepadDeviceOhos device(1, "Pad", 0, 0);

  base::WeakPtr<AbstractHapticGamepad> weak = device.GetWeakPtr();
  EXPECT_TRUE(weak);
}

TEST(GamepadDeviceOhosTest, SetVibrationAndZeroVibrationAreNoOps) {
  GamepadDeviceOhos device(1, "Pad", 0, 0);

  // These methods intentionally do nothing for OHOS devices; calling them
  // must not crash.
  device.SetVibration(nullptr);
  device.SetZeroVibration();
}

}  // namespace
}  // namespace device
