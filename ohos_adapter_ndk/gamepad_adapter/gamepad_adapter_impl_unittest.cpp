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

#include <gtest/gtest.h>

// clang-format off
#define private public
#include "arkweb/ohos_adapter_ndk/gamepad_adapter/gamepad_adapter_impl.h"
#undef private
// clang-format on

namespace OHOS::NWeb {
namespace {

class GamepadAdapterImplTest : public testing::Test {};

TEST_F(GamepadAdapterImplTest, ConstructorAndDestructor) {
  GamepadAdapterImpl adapter;
  SUCCEED();
}

TEST_F(GamepadAdapterImplTest, NullDeviceEvent) {
  GamepadAdapterImpl::OnGameDeviceEvent(nullptr);
  SUCCEED();
}

TEST_F(GamepadAdapterImplTest, NullButtonEvent) {
  GamepadAdapterImpl::OnGamePadButtonEvent(nullptr);
  SUCCEED();
}

TEST_F(GamepadAdapterImplTest, NullAxisEvent) {
  GamepadAdapterImpl::OnGamePadAxisEvent(nullptr);
  SUCCEED();
}

TEST_F(GamepadAdapterImplTest, EnumerateExistingDevices) {
  GamepadAdapterImpl adapter;
  adapter.EnumerateExistingDevices();
  SUCCEED();
}

TEST_F(GamepadAdapterImplTest, MultipleSequentialInstances) {
  {
    GamepadAdapterImpl adapter;
    adapter.EnumerateExistingDevices();
  }
  {
    GamepadAdapterImpl adapter;
    adapter.EnumerateExistingDevices();
  }
  SUCCEED();
}

}  // namespace
}  // namespace OHOS::NWeb
