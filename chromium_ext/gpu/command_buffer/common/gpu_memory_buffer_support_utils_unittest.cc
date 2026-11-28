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

#include "arkweb/chromium_ext/gpu/command_buffer/common/gpu_memory_buffer_support_utils.h"

#include "testing/gtest/include/gtest/gtest.h"

namespace gpu {
namespace {

TEST(GpuMemoryBufferSupportUtilsTest, WholeImage) {
  EXPECT_EQ(GetPlaneSharedImageFormat(viz::SinglePlaneFormat::kRGBA_8888,
                                     std::nullopt),
            viz::SinglePlaneFormat::kRGBA_8888);
}

TEST(GpuMemoryBufferSupportUtilsTest, MultiPlaneFormats) {
  EXPECT_EQ(GetPlaneSharedImageFormat(viz::MultiPlaneFormat::kNV12, 0),
            viz::SinglePlaneFormat::kR_8);
  EXPECT_EQ(GetPlaneSharedImageFormat(viz::MultiPlaneFormat::kNV12, 1),
            viz::SinglePlaneFormat::kRG_88);
  EXPECT_EQ(GetPlaneSharedImageFormat(viz::MultiPlaneFormat::kNV12A, 0),
            viz::SinglePlaneFormat::kR_8);
  EXPECT_EQ(GetPlaneSharedImageFormat(viz::MultiPlaneFormat::kNV12A, 1),
            viz::SinglePlaneFormat::kRG_88);
  EXPECT_EQ(GetPlaneSharedImageFormat(viz::MultiPlaneFormat::kNV12A, 2),
            viz::SinglePlaneFormat::kR_8);
  EXPECT_EQ(GetPlaneSharedImageFormat(viz::MultiPlaneFormat::kYV12, 0),
            viz::SinglePlaneFormat::kR_8);
  EXPECT_EQ(GetPlaneSharedImageFormat(viz::MultiPlaneFormat::kYV12, 1),
            viz::SinglePlaneFormat::kR_8);
  EXPECT_EQ(GetPlaneSharedImageFormat(viz::MultiPlaneFormat::kYV12, 2),
            viz::SinglePlaneFormat::kR_8);
  EXPECT_EQ(GetPlaneSharedImageFormat(viz::MultiPlaneFormat::kP010, 0),
            viz::SinglePlaneFormat::kR_16);
  EXPECT_EQ(GetPlaneSharedImageFormat(viz::MultiPlaneFormat::kP010, 1),
            viz::SinglePlaneFormat::kRG_1616);
  EXPECT_DEATH(GetPlaneSharedImageFormat(viz::SinglePlaneFormat::kRGBA_8888, 0),
               "");
  EXPECT_DEATH(GetPlaneSharedImageFormat(viz::MultiPlaneFormat::kNV12, 2), "");
}

}  // namespace
}  // namespace gpu
