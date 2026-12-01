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

#include "arkweb/ohos_adapter_ndk/gamepad_adapter/gamepad_platform_data_fetcher_bridge.h"

namespace device {
namespace {

struct CapturedState {
  int count = 0;
  void* user_data = nullptr;
  GamepadDeviceStateEvent event{};
};

struct CapturedButton {
  int count = 0;
  void* user_data = nullptr;
  GamepadButtonEvent event{};
};

struct CapturedAxis {
  int count = 0;
  void* user_data = nullptr;
  GamepadAxisEvent event{};
};

CapturedState g_state;
CapturedButton g_button;
CapturedAxis g_axis;

void ResetCaptured() {
  g_state = {};
  g_button = {};
  g_axis = {};
}

void OnDeviceState(void* user_data, const GamepadDeviceStateEvent& event) {
  g_state.count++;
  g_state.user_data = user_data;
  g_state.event = event;
}

void OnButton(void* user_data, const GamepadButtonEvent& event) {
  g_button.count++;
  g_button.user_data = user_data;
  g_button.event = event;
}

void OnAxis(void* user_data, const GamepadAxisEvent& event) {
  g_axis.count++;
  g_axis.user_data = user_data;
  g_axis.event = event;
}

class GamepadFetcherBridgeTest : public testing::Test {
 protected:
  void SetUp() override {
    UnregisterGamepadFetcherCallbacks();
    ResetCaptured();
  }

  void TearDown() override { UnregisterGamepadFetcherCallbacks(); }
};

TEST_F(GamepadFetcherBridgeTest, RegisterAndDeviceConnected) {
  int user_data = 0;
  RegisterGamepadFetcherCallbacks(&user_data, OnDeviceState, OnButton, OnAxis);

  OnGamepadDeviceConnected(7, "test_pad", 0x1234, 0x5678);

  EXPECT_EQ(g_state.count, 1);
  EXPECT_EQ(g_state.user_data, &user_data);
  EXPECT_EQ(g_state.event.device_id, 7);
  EXPECT_TRUE(g_state.event.connected);
  ASSERT_NE(g_state.event.device_name, nullptr);
  EXPECT_STREQ(g_state.event.device_name, "test_pad");
  EXPECT_EQ(g_state.event.vendor_id, 0x1234);
  EXPECT_EQ(g_state.event.product_id, 0x5678);
}

TEST_F(GamepadFetcherBridgeTest, DeviceDisconnected) {
  RegisterGamepadFetcherCallbacks(nullptr, OnDeviceState, OnButton, OnAxis);

  OnGamepadDeviceDisconnected(9);

  EXPECT_EQ(g_state.count, 1);
  EXPECT_EQ(g_state.event.device_id, 9);
  EXPECT_FALSE(g_state.event.connected);
  EXPECT_EQ(g_state.event.device_name, nullptr);
  EXPECT_EQ(g_state.event.vendor_id, 0);
  EXPECT_EQ(g_state.event.product_id, 0);
}

TEST_F(GamepadFetcherBridgeTest, ButtonEvent) {
  int user_data = 0;
  RegisterGamepadFetcherCallbacks(&user_data, OnDeviceState, OnButton, OnAxis);

  OnGamepadButtonEvent(3, 42, true);

  EXPECT_EQ(g_button.count, 1);
  EXPECT_EQ(g_button.user_data, &user_data);
  EXPECT_EQ(g_button.event.device_id, 3);
  EXPECT_EQ(g_button.event.button_code, 42);
  EXPECT_TRUE(g_button.event.pressed);
}

TEST_F(GamepadFetcherBridgeTest, AxisEvent) {
  int user_data = 0;
  RegisterGamepadFetcherCallbacks(&user_data, OnDeviceState, OnButton, OnAxis);

  OnGamepadAxisEvent(5, 2, 1.5f, -2.5f);

  EXPECT_EQ(g_axis.count, 1);
  EXPECT_EQ(g_axis.user_data, &user_data);
  EXPECT_EQ(g_axis.event.device_id, 5);
  EXPECT_EQ(g_axis.event.axis_type, 2);
  EXPECT_FLOAT_EQ(g_axis.event.x, 1.5f);
  EXPECT_FLOAT_EQ(g_axis.event.y, -2.5f);
}

TEST_F(GamepadFetcherBridgeTest, NoCallbacksRegistered) {
  OnGamepadDeviceConnected(1, "pad", 1, 2);
  OnGamepadDeviceDisconnected(1);
  OnGamepadButtonEvent(1, 1, true);
  OnGamepadAxisEvent(1, 1, 1.0f, 1.0f);

  EXPECT_EQ(g_state.count, 0);
  EXPECT_EQ(g_button.count, 0);
  EXPECT_EQ(g_axis.count, 0);
}

TEST_F(GamepadFetcherBridgeTest, RegisterOverwritesPreviousCallbacks) {
  RegisterGamepadFetcherCallbacks(nullptr, OnDeviceState, OnButton, OnAxis);
  UnregisterGamepadFetcherCallbacks();
  RegisterGamepadFetcherCallbacks(nullptr, OnDeviceState, OnButton, OnAxis);

  OnGamepadDeviceConnected(2, "pad", 0, 0);

  EXPECT_EQ(g_state.count, 1);
}

TEST_F(GamepadFetcherBridgeTest, UnregisterStopsCallbacks) {
  RegisterGamepadFetcherCallbacks(nullptr, OnDeviceState, OnButton, OnAxis);
  OnGamepadDeviceConnected(2, "pad", 0, 0);
  EXPECT_EQ(g_state.count, 1);

  UnregisterGamepadFetcherCallbacks();
  OnGamepadDeviceConnected(3, "pad2", 0, 0);
  EXPECT_EQ(g_state.count, 1);
}

TEST_F(GamepadFetcherBridgeTest, EnumerateBeforeRegister) {
  EnumerateExistingGamepadDevices();
  EXPECT_EQ(g_state.count, 0);
}

TEST_F(GamepadFetcherBridgeTest, EnumerateAfterRegister) {
  RegisterGamepadFetcherCallbacks(nullptr, OnDeviceState, OnButton, OnAxis);
  EnumerateExistingGamepadDevices();
  SUCCEED();
}

}  // namespace
}  // namespace device
