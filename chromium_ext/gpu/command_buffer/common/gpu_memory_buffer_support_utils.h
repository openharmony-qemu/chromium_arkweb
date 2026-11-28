// Copyright (c) 2025 Huawei Device Co., Ltd. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef GPU_COMMAND_BUFFER_COMMON_GPU_MEMORY_BUFFER_SUPPORT_UTILS_H_
#define GPU_COMMAND_BUFFER_COMMON_GPU_MEMORY_BUFFER_SUPPORT_UTILS_H_

#include <optional>

#include "components/viz/common/resources/shared_image_format.h"
#include "gpu/gpu_export.h"

namespace gpu {

// A missing index selects the whole image.
GPU_EXPORT viz::SharedImageFormat GetPlaneSharedImageFormat(
    viz::SharedImageFormat format,
    std::optional<int> plane_index);

}  // namespace gpu

#endif  // GPU_COMMAND_BUFFER_COMMON_GPU_MEMORY_BUFFER_SUPPORT_UTILS_H_
