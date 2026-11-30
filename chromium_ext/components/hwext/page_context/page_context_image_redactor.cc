// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0.

#include "arkweb/chromium_ext/components/hwext/page_context/page_context_image_redactor.h"

#include <algorithm>
#include <utility>
#include "third_party/skia/include/core/SkCanvas.h"
#include "third_party/skia/include/core/SkImage.h"
#include "third_party/skia/include/core/SkPaint.h"
#include "third_party/skia/include/core/SkSamplingOptions.h"
#include "third_party/skia/include/core/SkSurface.h"
#include "third_party/skia/include/effects/SkImageFilters.h"
#include "ui/gfx/geometry/skia_conversions.h"

namespace hwext::page_context {
bool BlurPageContextRegions(SkBitmap& bitmap,
                            base::span<const gfx::RectF> sensitive_rects) {
  if (bitmap.drawsNothing())
    return false;
  if (sensitive_rects.empty())
    return true;
  auto image = SkImages::RasterFromBitmap(bitmap);
  auto output = SkSurfaces::Raster(bitmap.info());
  if (!image || !output)
    return false;
  SkCanvas* canvas = output->getCanvas();
  canvas->drawImage(image, 0, 0);
  const gfx::RectF bounds(0, 0, bitmap.width(), bitmap.height());
  for (const auto& region : sensitive_rects) {
    const gfx::RectF rect = gfx::IntersectRects(region, bounds);
    if (rect.IsEmpty())
      continue;
    // All sampling reads the original image, so overlapping regions never
    // accumulate blur. Only the local protected rectangle is written.
    const float sigma = std::max(8.0f, std::min(rect.width(), rect.height()) / 2);
    SkPaint paint;
    auto filter = SkImageFilters::Blur(sigma, sigma, SkTileMode::kClamp, nullptr);
    if (!filter)
      return false;
    paint.setImageFilter(std::move(filter));
    canvas->save();
    canvas->clipRect(gfx::RectFToSkRect(rect));
    canvas->drawImage(image, 0, 0, SkSamplingOptions(), &paint);
    canvas->restore();
  }
  return output->readPixels(bitmap.pixmap(), 0, 0);
}
}  // namespace hwext::page_context
