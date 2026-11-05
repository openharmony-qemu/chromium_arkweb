// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0.

#ifndef ARKWEB_CHROMIUM_EXT_COMPONENTS_HWEXT_PAGE_CONTEXT_PAGE_CONTEXT_IMAGE_REDACTOR_H_
#define ARKWEB_CHROMIUM_EXT_COMPONENTS_HWEXT_PAGE_CONTEXT_PAGE_CONTEXT_IMAGE_REDACTOR_H_
#include "base/containers/span.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/gfx/geometry/rect_f.h"
namespace hwext::page_context {
// Blurs sensitive rectangles in bitmap coordinates, preserving other pixels.
bool BlurPageContextRegions(SkBitmap& bitmap,
                            base::span<const gfx::RectF> sensitive_rects);
}  // namespace hwext::page_context
#endif
