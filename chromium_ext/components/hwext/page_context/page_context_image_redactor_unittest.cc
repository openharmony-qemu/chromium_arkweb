// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0.

#include "arkweb/chromium_ext/components/hwext/page_context/page_context_image_redactor.h"

#include <vector>
#include "testing/gtest/include/gtest/gtest.h"

namespace hwext::page_context {
TEST(PageContextImageRedactorTest, BitmapRowPaddingAndNormalPixelsArePreserved) {
  constexpr int kWidth = 40, kHeight = 30, kStride = 48;
  std::vector<uint32_t> pixels(kStride * kHeight, 0x12345678);
  for (int y = 0; y < kHeight; ++y)
    for (int x = 0; x < kWidth; ++x)
      pixels[y * kStride + x] = x % 2 ? SK_ColorBLACK : SK_ColorWHITE;
  SkBitmap bitmap;
  ASSERT_TRUE(bitmap.installPixels(SkImageInfo::MakeN32Premul(kWidth, kHeight),
                                   pixels.data(), kStride * sizeof(uint32_t)));
  const std::vector<gfx::RectF> rects = {gfx::RectF(5, 5, 10, 10)};
  ASSERT_TRUE(BlurPageContextRegions(bitmap, rects));
  EXPECT_NE(SK_ColorWHITE, pixels[10 * kStride + 10]);
  EXPECT_EQ(SK_ColorWHITE, pixels[20 * kStride + 20]);
  EXPECT_EQ(0x12345678u, pixels[kWidth]);
}

TEST(PageContextImageRedactorTest, ClippedRectanglesLeaveNormalPixelsUntouched) {
  SkBitmap bitmap;
  bitmap.allocN32Pixels(20, 20);
  for (int y = 0; y < 20; ++y)
    for (int x = 0; x < 20; ++x)
      *bitmap.getAddr32(x, y) = x % 2 ? SK_ColorBLACK : SK_ColorWHITE;
  const std::vector<gfx::RectF> rects = {
      gfx::RectF(-30, -30, 5, 5), gfx::RectF(-5, 5, 15, 10)};
  ASSERT_TRUE(BlurPageContextRegions(bitmap, rects));
  EXPECT_NE(SK_ColorWHITE, bitmap.getColor(6, 10));
  EXPECT_EQ(SK_ColorBLACK, bitmap.getColor(15, 10));
  EXPECT_EQ(SK_ColorWHITE, bitmap.getColor(6, 16));
}

TEST(PageContextImageRedactorTest, EmptyBitmapFails) {
  SkBitmap bitmap;
  EXPECT_FALSE(BlurPageContextRegions(bitmap, {}));
}
}  // namespace hwext::page_context
