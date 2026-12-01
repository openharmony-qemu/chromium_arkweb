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

#include "base/run_loop.h"
#include "base/test/task_environment.h"
#include "device/gamepad/gamepad_data_fetcher.h"
#include "device/gamepad/gamepad_device_ohos.h"
#include "device/gamepad/gamepad_ohos_layout.h"
#include "device/gamepad/public/cpp/gamepad.h"
#include "arkweb/ohos_adapter_ndk/gamepad_adapter/gamepad_platform_data_fetcher_bridge.h"

#define private public
#include "device/gamepad/gamepad_platform_data_fetcher_ohos.h"
#undef private

#include "testing/gtest/include/gtest/gtest.h"

namespace device {
namespace {

class GamepadPlatformDataFetcherOhosTest : public testing::Test {
 protected:
  void SetUp() override {
    fetcher_.polling_task_runner_ =
        base::SequencedTaskRunner::GetCurrentDefault();
  }

  void TearDown() override { fetcher_.devices_.clear(); }

  GamepadDeviceOhos* ConnectDevice(int32_t device_id,
                                   const std::string& name = "Pad") {
    fetcher_.HandleDeviceStateEvent(device_id, true, name, 0x1234, 0x5678);
    return fetcher_.GetDeviceWithDeviceId(device_id);
  }

  base::test::SingleThreadTaskEnvironment task_environment_;
  GamepadPlatformDataFetcherOhos fetcher_;
};

TEST_F(GamepadPlatformDataFetcherOhosTest, FactoryCreatesFetcherWithOhosSource) {
  GamepadPlatformDataFetcherOhos::Factory factory;
  EXPECT_EQ(factory.source(), GamepadSource::kOhos);
  EXPECT_EQ(GamepadPlatformDataFetcherOhos::Factory::static_source(),
            GamepadSource::kOhos);

  std::unique_ptr<GamepadDataFetcher> fetcher = factory.CreateDataFetcher();
  ASSERT_NE(fetcher, nullptr);
  EXPECT_EQ(fetcher->source(), GamepadSource::kOhos);
}

TEST_F(GamepadPlatformDataFetcherOhosTest, ConnectedDeviceIsCreated) {
  GamepadDeviceOhos* device = ConnectDevice(3, "My Pad");
  ASSERT_NE(device, nullptr);
  EXPECT_EQ(device->GetName(), "My Pad");
  EXPECT_EQ(device->GetVendorId(), 0x1234);
  EXPECT_EQ(device->GetProductId(), 0x5678);
  EXPECT_FALSE(device->IsEmpty());
}

TEST_F(GamepadPlatformDataFetcherOhosTest, DisconnectedDeviceIsRemoved) {
  ASSERT_NE(ConnectDevice(3), nullptr);

  fetcher_.HandleDeviceStateEvent(3, false, "", 0, 0);
  EXPECT_EQ(fetcher_.GetDeviceWithDeviceId(3), nullptr);
}

TEST_F(GamepadPlatformDataFetcherOhosTest, ButtonEventUpdatesConnectedDevice) {
  ASSERT_NE(ConnectDevice(3), nullptr);

  fetcher_.HandleButtonEvent(3, kOhosButtonA, true);

  Gamepad pad;
  fetcher_.GetDeviceWithDeviceId(3)->ReadPadState(&pad);
  EXPECT_TRUE(pad.buttons[kOhosButtonA].pressed);
  EXPECT_FLOAT_EQ(pad.buttons[kOhosButtonA].value, 1.0f);
}

TEST_F(GamepadPlatformDataFetcherOhosTest, ButtonEventForUnknownDeviceIsIgnored) {
  fetcher_.HandleButtonEvent(/*device_id=*/99, kOhosButtonA, true);
  EXPECT_EQ(fetcher_.GetDeviceWithDeviceId(99), nullptr);
}

TEST_F(GamepadPlatformDataFetcherOhosTest, AxisEventUpdatesConnectedDevice) {
  ASSERT_NE(ConnectDevice(3), nullptr);

  fetcher_.HandleAxisEvent(3, kOhosAxisLeftStickX, 0.5f, -0.5f);

  Gamepad pad;
  fetcher_.GetDeviceWithDeviceId(3)->ReadPadState(&pad);
  EXPECT_FLOAT_EQ(pad.axes[kOhosAxisLeftStickX], 0.5f);
  EXPECT_FLOAT_EQ(pad.axes[kOhosAxisLeftStickY], -0.5f);
}

TEST_F(GamepadPlatformDataFetcherOhosTest, AxisEventForUnknownDeviceIsIgnored) {
  fetcher_.HandleAxisEvent(/*device_id=*/99, kOhosAxisLeftStickX, 0.5f, 0.5f);
  EXPECT_EQ(fetcher_.GetDeviceWithDeviceId(99), nullptr);
}

TEST_F(GamepadPlatformDataFetcherOhosTest, GetGamepadDataWithoutProviderIsSafe) {
  ASSERT_NE(ConnectDevice(3), nullptr);

  // No GamepadPadStateProvider is attached, so GetPadState returns nullptr and
  // the fetcher must skip the device without crashing.
  fetcher_.GetGamepadData(/*devices_changed_hint=*/false);
}

TEST_F(GamepadPlatformDataFetcherOhosTest, DisconnectUnrecognizedGamepad) {
  EXPECT_FALSE(fetcher_.DisconnectUnrecognizedGamepad(3));

  ASSERT_NE(ConnectDevice(3), nullptr);
  EXPECT_TRUE(fetcher_.DisconnectUnrecognizedGamepad(3));
  EXPECT_EQ(fetcher_.GetDeviceWithDeviceId(3), nullptr);
}

TEST_F(GamepadPlatformDataFetcherOhosTest, PostDeviceStateEventCreatesDevice) {
  GamepadDeviceStateEvent event{5, true, "Posted Pad", 0x1111, 0x2222};
  fetcher_.PostDeviceStateEvent(event);
  base::RunLoop().RunUntilIdle();

  GamepadDeviceOhos* device = fetcher_.GetDeviceWithDeviceId(5);
  ASSERT_NE(device, nullptr);
  EXPECT_EQ(device->GetName(), "Posted Pad");
  EXPECT_EQ(device->GetVendorId(), 0x1111);
  EXPECT_EQ(device->GetProductId(), 0x2222);
}

TEST_F(GamepadPlatformDataFetcherOhosTest, PostButtonEventUpdatesDevice) {
  ASSERT_NE(ConnectDevice(5), nullptr);

  GamepadButtonEvent event{5, kOhosButtonB, true};
  fetcher_.PostButtonEvent(event);
  base::RunLoop().RunUntilIdle();

  Gamepad pad;
  fetcher_.GetDeviceWithDeviceId(5)->ReadPadState(&pad);
  EXPECT_TRUE(pad.buttons[kOhosButtonB].pressed);
}

TEST_F(GamepadPlatformDataFetcherOhosTest, PostAxisEventUpdatesDevice) {
  ASSERT_NE(ConnectDevice(5), nullptr);

  GamepadAxisEvent event{5, kOhosAxisRightStickX, 0.25f, 0.75f};
  fetcher_.PostAxisEvent(event);
  base::RunLoop().RunUntilIdle();

  Gamepad pad;
  fetcher_.GetDeviceWithDeviceId(5)->ReadPadState(&pad);
  EXPECT_FLOAT_EQ(pad.axes[kOhosAxisRightStickX], 0.25f);
  EXPECT_FLOAT_EQ(pad.axes[kOhosAxisRightStickY], 0.75f);
}

TEST_F(GamepadPlatformDataFetcherOhosTest, PlayEffectReportsError) {
  bool callback_called = false;
  fetcher_.PlayEffect(
      /*pad_index=*/0,
      mojom::GamepadHapticEffectType::GamepadHapticEffectTypeDualRumble,
      mojom::GamepadEffectParameters::New(),
      base::BindOnce(
          [](bool* called, mojom::GamepadHapticsResult result) {
            *called = true;
            EXPECT_EQ(result,
                      mojom::GamepadHapticsResult::GamepadHapticsResultError);
          },
          &callback_called),
      base::SequencedTaskRunner::GetCurrentDefault());
  base::RunLoop().RunUntilIdle();

  EXPECT_TRUE(callback_called);
}

TEST_F(GamepadPlatformDataFetcherOhosTest, ResetVibrationReportsError) {
  bool callback_called = false;
  fetcher_.ResetVibration(
      /*pad_index=*/0,
      base::BindOnce(
          [](bool* called, mojom::GamepadHapticsResult result) {
            *called = true;
            EXPECT_EQ(result,
                      mojom::GamepadHapticsResult::GamepadHapticsResultError);
          },
          &callback_called),
      base::SequencedTaskRunner::GetCurrentDefault());
  base::RunLoop().RunUntilIdle();

  EXPECT_TRUE(callback_called);
}

}  // namespace
}  // namespace device
