// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
// http://www.apache.org/licenses/LICENSE-2.0
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.

#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/page_context_screenshot.h"

#include "base/base64.h"
#include "arkweb/chromium_ext/components/hwext/page_context/page_context_image_redactor.h"
#include "ui/gfx/codec/png_codec.h"

namespace extensions {

base::expected<PageContextScreenshot, std::string> EncodePageContextScreenshot(
    SkBitmap bitmap,
    std::vector<gfx::RectF> sensitive_rects,
    gfx::Size apc_viewport_size) {
  if (bitmap.drawsNothing() || apc_viewport_size.IsEmpty()) {
    return base::unexpected("collection_failed");
  }
  const float scale_x = static_cast<float>(bitmap.width()) /
                        apc_viewport_size.width();
  const float scale_y = static_cast<float>(bitmap.height()) /
                        apc_viewport_size.height();
  for (auto& rect : sensitive_rects)
    rect.Scale(scale_x, scale_y);
  if (!hwext::page_context::BlurPageContextRegions(bitmap, sensitive_rects)) {
    return base::unexpected("resource_exhausted");
  }
  auto png = gfx::PNGCodec::EncodeBGRASkBitmap(bitmap, false);
  if (!png)
    return base::unexpected("collection_failed");
  return PageContextScreenshot{base::Base64Encode(*png),
                               bitmap.width(), bitmap.height()};
}

}  // namespace extensions
