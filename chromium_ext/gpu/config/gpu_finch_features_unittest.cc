/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#include <memory>
#include <string>
#include "gpu/config/gpu_finch_features.h"
#include "gpu/config/gpu_feature_info.h"

#include "arkweb/chromium_ext/content/public/common/content_switches_ext.h"
#include "arkweb/chromium_ext/gpu/config/gpu_finch_features_ext.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace features {

class gpufinchfeaturesTest : public ::testing::Test {
 public:
  void SetUp() {
    base::CommandLine::Reset();
    const char* argv[] = {""};
    base::CommandLine::Init(1, argv);
  }
};

TEST_F(gpufinchfeaturesTest, IsDrDcEnabledTest) {
  gpu::GpuFeatureInfo gpu_feature_info;
  auto result = features::IsDrDcEnabled(gpu_feature_info);
  EXPECT_FALSE(result);
}

#if BUILDFLAG(ARKWEB_VULKAN)
TEST_F(gpufinchfeaturesTest, VulkanSwitchTest) {
  auto* cmd = base::CommandLine::ForCurrentProcess();
  EXPECT_FALSE(cmd->HasSwitch(switches::kOhosEnableVulkan));
  cmd->AppendSwitch(switches::kOhosEnableVulkan);
  EXPECT_TRUE(cmd->HasSwitch(switches::kOhosEnableVulkan));
  cmd->RemoveSwitch(switches::kOhosEnableVulkan);
  EXPECT_FALSE(cmd->HasSwitch(switches::kOhosEnableVulkan));
}
#endif

#if BUILDFLAG(ARKWEB_DRDC)
TEST_F(gpufinchfeaturesTest, DrDcSwitchTest) {
  auto* cmd = base::CommandLine::ForCurrentProcess();
  EXPECT_FALSE(cmd->HasSwitch(::switches::kOhosEnableDrDc));
  cmd->AppendSwitch(::switches::kOhosEnableDrDc);
  EXPECT_TRUE(cmd->HasSwitch(::switches::kOhosEnableDrDc));
  cmd->RemoveSwitch(::switches::kOhosEnableDrDc);
  EXPECT_FALSE(cmd->HasSwitch(::switches::kOhosEnableDrDc));
}
#endif

// ---- Direct-call tests ----
// gpu_finch_features_ext.cc uses the NDK OhosAdapterHelper
// (third_party/ohos_ndk/...), which has no SetInstance() test hook, so the
// system-properties adapter cannot be injected here. These tests execute the
// real function bodies; the concrete branch taken depends on the device's
// web.ohos.vulkan property.
#if BUILDFLAG(ARKWEB_VULKAN)
class GpuFinchFeaturesVulkanTest : public ::testing::Test {
 public:
  void SetUp() override {
    base::CommandLine::Reset();
    const char* argv[] = {""};
    base::CommandLine::Init(1, argv);
  }
};

TEST_F(GpuFinchFeaturesVulkanTest, IsEnableVulkan_Executes) {
  EXPECT_NO_FATAL_FAILURE({ (void)features::IsEnableVulkan(); });
}

TEST_F(GpuFinchFeaturesVulkanTest, IsEnableVulkan_WithCmdSwitch) {
  base::CommandLine::ForCurrentProcess()->AppendSwitch(
      switches::kOhosEnableVulkan);
  EXPECT_NO_FATAL_FAILURE({ (void)features::IsEnableVulkan(); });
}

// NOTE: IsArkWebVulkanRotationDssEnabled() is not exercised here. It is
// introduced by the "vulkan rotation keep dss" change, which is not present
// in every branch this test file is built against.
#endif  // BUILDFLAG(ARKWEB_VULKAN)

#if BUILDFLAG(ARKWEB_DRDC)
class GpuFinchFeaturesDrDcTest : public ::testing::Test {
 public:
  void SetUp() override {
    base::CommandLine::Reset();
    const char* argv[] = {""};
    base::CommandLine::Init(1, argv);
  }
};

TEST_F(GpuFinchFeaturesDrDcTest, IsDrDcForVulkan_Executes) {
  EXPECT_NO_FATAL_FAILURE({ (void)features::IsDrDcForVulkan(); });
}

TEST_F(GpuFinchFeaturesDrDcTest, IsDrDcForVulkan_WithCmdSwitch) {
  base::CommandLine::ForCurrentProcess()->AppendSwitch(
      ::switches::kOhosEnableDrDc);
  EXPECT_NO_FATAL_FAILURE({ (void)features::IsDrDcForVulkan(); });
}
#endif  // BUILDFLAG(ARKWEB_DRDC)

}  // namespace features
