// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0.

#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/page_context_screenshot.h"

#include "base/base64.h"
#include "base/containers/span.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/gfx/codec/png_codec.h"

namespace extensions {
namespace {
SkBitmap Pattern() {
  SkBitmap bitmap;
  bitmap.allocN32Pixels(100, 50);
  for (int y = 0; y < bitmap.height(); ++y)
    for (int x = 0; x < bitmap.width(); ++x)
      *bitmap.getAddr32(x, y) = x % 2 ? SK_ColorBLACK : SK_ColorWHITE;
  return bitmap;
}
SkBitmap Decode(const PageContextScreenshot& encoded) {
  std::string bytes;
  EXPECT_TRUE(base::Base64Decode(encoded.data_base64, &bytes));
  return gfx::PNGCodec::Decode(base::as_byte_span(bytes));
}

TEST(PageContextScreenshotTest, SensitiveFieldsBlurAndNormalPixelsRemain) {
  const SkBitmap original = Pattern();
  auto result = EncodePageContextScreenshot(
      Pattern(), {gfx::RectF(5, 5, 20, 20), gfx::RectF(35, 5, 20, 20)},
      gfx::Size(100, 50));
  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(100, result->width);
  EXPECT_EQ(50, result->height);
  auto bitmap = Decode(*result);
  ASSERT_FALSE(bitmap.drawsNothing());
  EXPECT_NE(original.getColor(10, 10), bitmap.getColor(10, 10));
  EXPECT_NE(original.getColor(40, 10), bitmap.getColor(40, 10));
  EXPECT_EQ(original.getColor(70, 10), bitmap.getColor(70, 10));
  EXPECT_EQ(original.getColor(30, 30), bitmap.getColor(30, 30));
}

TEST(PageContextScreenshotTest, ApcCoordinatesScaleIndependentlyOnBothAxes) {
  auto result = EncodePageContextScreenshot(
      Pattern(), {gfx::RectF(5, 10, 10, 20)}, gfx::Size(50, 100));
  ASSERT_TRUE(result.has_value());
  auto bitmap = Decode(*result);
  ASSERT_FALSE(bitmap.drawsNothing());
  EXPECT_NE(SK_ColorWHITE, bitmap.getColor(20, 10));
  EXPECT_EQ(SK_ColorWHITE, bitmap.getColor(8, 10));
  EXPECT_EQ(SK_ColorWHITE, bitmap.getColor(20, 17));
}

TEST(PageContextScreenshotTest, NormalPageNeedsNoProtectedRegion) {
  auto result = EncodePageContextScreenshot(Pattern(), {}, gfx::Size(100, 50));
  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(SK_ColorWHITE, Decode(*result).getColor(10, 10));
  EXPECT_EQ(SK_ColorBLACK, Decode(*result).getColor(11, 10));
}

TEST(PageContextScreenshotTest, EmptyCaptureOrViewportIsError) {
  EXPECT_FALSE(
      EncodePageContextScreenshot({}, {}, gfx::Size(100, 50)).has_value());
  EXPECT_FALSE(EncodePageContextScreenshot(Pattern(), {}, {}).has_value());
}
}  // namespace
}  // namespace extensions
