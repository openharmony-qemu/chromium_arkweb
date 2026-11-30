// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0.

#ifndef ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_RENDERER_HOST_PAGE_CONTEXT_POPUP_CAPTURE_H_
#define ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_RENDERER_HOST_PAGE_CONTEXT_POPUP_CAPTURE_H_

#include "base/functional/callback_forward.h"
#include "content/common/content_export.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/gfx/geometry/vector2d.h"

namespace content {
class WebContents;

CONTENT_EXPORT SkBitmap MergePageContextPopup(SkBitmap main,
                                             const SkBitmap& popup,
                                             const gfx::Vector2d& offset);

CONTENT_EXPORT void CopyPageContextScreenshot(
    WebContents& contents,
    base::OnceCallback<void(SkBitmap)> callback);
}  // namespace content
#endif
