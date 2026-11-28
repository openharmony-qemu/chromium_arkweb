// Copyright (c) 2025 Huawei Device Co., Ltd. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "arkweb/chromium_ext/gpu/command_buffer/common/gpu_memory_buffer_support_utils.h"

#include "base/check.h"

namespace gpu {

viz::SharedImageFormat GetPlaneSharedImageFormat(
    viz::SharedImageFormat format,
    std::optional<int> plane_index) {
  if (!plane_index) {
    return format;
  }

  CHECK(format == viz::MultiPlaneFormat::kNV12 ||
        format == viz::MultiPlaneFormat::kNV12A ||
        format == viz::MultiPlaneFormat::kYV12 ||
        format == viz::MultiPlaneFormat::kP010);
  CHECK(format.IsValidPlaneIndex(*plane_index));
  const bool has_two_channels = format.NumChannelsInPlane(*plane_index) == 2;
  if (format == viz::MultiPlaneFormat::kP010) {
    return has_two_channels ? viz::SinglePlaneFormat::kRG_1616
                            : viz::SinglePlaneFormat::kR_16;
  }
  return has_two_channels ? viz::SinglePlaneFormat::kRG_88
                          : viz::SinglePlaneFormat::kR_8;
}

}  // namespace gpu
