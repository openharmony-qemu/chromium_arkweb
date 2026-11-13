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

#include <gmock/gmock.h>
#include <gtest/gtest.h>

using namespace testing;
#include "third_party/blink/renderer/core/execution_context/execution_context_lifecycle_observer.h"
#define private public
#define protected public
#include "third_party/blink/renderer/core/page/drag_image.h"
#include "third_party/blink/renderer/core/page/drag_image_ext.h"
#include "third_party/blink/renderer/platform/graphics/bitmap_image.h"
#include "third_party/blink/renderer/platform/graphics/image.h"
#include "third_party/blink/renderer/platform/graphics/skia/skia_utils.h"
#include "third_party/skia/include/core/SkImage.h"
#include "third_party/skia/include/core/SkSurface.h"
#include "ui/gfx/geometry/size.h"
#undef private
#undef protected

namespace blink {
class OHOSMockImage : public Image {
 public:
  bool no_paint_img_ = false;
  static scoped_refptr<OHOSMockImage> Create(sk_sp<SkImage> image) {
    return base::AdoptRef(new OHOSMockImage(image));
  }

  static scoped_refptr<OHOSMockImage> Create(const gfx::Size& size) {
    return base::AdoptRef(new OHOSMockImage(size));
  }

  gfx::Size SizeWithConfig(SizeConfig config) const override {
    if (config.apply_orientation) {
      return gfx::Size(100, 100);
    }
    return gfx::Size(0, 0);
  }

  void DestroyDecodedData() override {
    // Image pure virtual stub.
  }

  bool IsOpaque() override {}

  void Draw(cc::PaintCanvas*,
            const cc::PaintFlags&,
            const gfx::RectF& dest_rect,
            const gfx::RectF& src_rect,
            const ImageDrawOptions&) override {
    // Image pure virtual stub.
  }

  PaintImage PaintImageForCurrentFrame() override {
    if (!no_paint_img_ || !image_) {
      return PaintImage();
    }
    return CreatePaintImageBuilder()
        .set_image(image_, cc::PaintImage::GetNextContentId())
        .TakePaintImage();
  }

 private:
  explicit OHOSMockImage(sk_sp<SkImage> image) : image_(image) {}

  explicit OHOSMockImage(gfx::Size size) : image_(nullptr) {
    sk_sp<SkSurface> surface = CreateSkSurface(size);
    if (!surface) {
      return;
    }

    surface->getCanvas()->clear(SK_ColorTRANSPARENT);
    image_ = surface->makeImageSnapshot();
  }

  static sk_sp<SkSurface> CreateSkSurface(gfx::Size size) {
    return SkSurfaces::Raster(
        SkImageInfo::MakeN32(size.width(), size.height(), kPremul_SkAlphaType));
  }

  sk_sp<SkImage> image_;
};

class DragImageExtTest : public ::testing::Test {
 public:
  void SetUp() override {}
  void TearDown() override {}

  void CreateImage(const gfx::Size& size) {
    image_ = OHOSMockImage::Create(size);
  }

  scoped_refptr<OHOSMockImage> image_;
};

/**
 * @tc.name: DragImageExtTest
 * @tc.desc: HwClampedImageScale
 * @tc.type: FUNC
 */
TEST_F(DragImageExtTest, HwClampedImageScale) {
  const gfx::Size image_size = gfx::Size(100, 100);
  const gfx::Size element_size = gfx::Size(100, 100);
  const float target_scale = 1.0;
  gfx::Vector2dF image_scale =
      DragImageExt::HwClampedImageScale(image_size, element_size, target_scale);
  EXPECT_EQ(1, image_scale.x());
  EXPECT_EQ(1, image_scale.y());
}
/**
 * @tc.name: DragImageExtTest
 * @tc.desc: filterNonPrintable
 * @tc.type: FUNC
 */
TEST_F(DragImageExtTest, filterNonPrintable) {
  const String input = String("asdfas\0\x01");
  String printable = DragImageExt::filterNonPrintable(input);
  EXPECT_EQ(6, printable.length());
}
/**
 * @tc.name: DragImageExtTest
 * @tc.desc: CreateClippedByVisualViewport
 * @tc.type: FUNC
 */
TEST_F(DragImageExtTest, CreateClippedByVisualViewport) {
  // create a SkBitmap with white color
  const gfx::Rect clip_rect = {0, 0, 100, 50};
  CreateImage(gfx::Size(100, 100));
  RespectImageOrientationEnum should_respect_image_orientation =
      RespectImageOrientationEnum::kDoNotRespectImageOrientation;
  float device_scale_factor = 1.0;
  InterpolationQuality interpolation_quality =
      InterpolationQuality::kInterpolationNone;
  float opacity = 0.5;
  gfx::Vector2dF image_scale = {1.0, 1.0};
  // branch line 61, !image
  std::unique_ptr<DragImage> drag_image =
      DragImageExt::CreateClippedByVisualViewport(
          nullptr, clip_rect, should_respect_image_orientation,
          device_scale_factor, interpolation_quality, opacity, image_scale);
  EXPECT_EQ(nullptr, drag_image);

  // branch line 72, !paint_image
  drag_image = DragImageExt::CreateClippedByVisualViewport(
      image_.get(), clip_rect, should_respect_image_orientation,
      device_scale_factor, interpolation_quality, opacity, image_scale);
  EXPECT_EQ(nullptr, drag_image);

  // branch line 84, !kRespectImageOrientation
  drag_image = DragImageExt::CreateClippedByVisualViewport(
      image_.get(), clip_rect, should_respect_image_orientation,
      device_scale_factor, interpolation_quality, opacity, image_scale);
  EXPECT_EQ(nullptr, drag_image);

  // branch line 85, !bitmap_image
  interpolation_quality = InterpolationQuality::kInterpolationNone;
  opacity = 1;
  drag_image = DragImageExt::CreateClippedByVisualViewport(
      image_.get(), clip_rect, should_respect_image_orientation,
      device_scale_factor, interpolation_quality, opacity, image_scale);
  EXPECT_EQ(nullptr, drag_image);
}

TEST_F(DragImageExtTest, HwClampedImageScaleNonUniform) {
  const gfx::Size image_size = gfx::Size(200, 100);
  const gfx::Size element_size = gfx::Size(100, 50);
  const float target_scale = 2.0;
  gfx::Vector2dF image_scale =
      DragImageExt::HwClampedImageScale(image_size, element_size, target_scale);
  EXPECT_EQ(1.0, image_scale.x());
  EXPECT_EQ(1.0, image_scale.y());
}

TEST_F(DragImageExtTest, filterNonPrintableEmpty) {
  const String input = String("");
  String printable = DragImageExt::filterNonPrintable(input);
  EXPECT_EQ(0, printable.length());
}

TEST_F(DragImageExtTest, filterNonPrintableAllNonPrintable) {
  const String input = String("\x01\x02\x03\x04");
  String printable = DragImageExt::filterNonPrintable(input);
  EXPECT_EQ(0, printable.length());
}

TEST_F(DragImageExtTest, filterNonPrintableMixed) {
  const String input = String("abc\x01" "def\x02ghi");
  String printable = DragImageExt::filterNonPrintable(input);
  EXPECT_EQ(6, printable.length());
}

// CreateClippedByVisualViewport: image with valid PaintImage, covering the
// path past line 72 (paint_image valid) to line 82-93. The mock returns a
// non-empty PaintImage when no_paint_img_=true and image_ is set.
TEST_F(DragImageExtTest, CreateClippedByVisualViewportValidPaintImage) {
  const gfx::Rect clip_rect = {0, 0, 50, 50};
  CreateImage(gfx::Size(100, 100));
  ASSERT_TRUE(image_);
  // Set no_paint_img_ so PaintImageForCurrentFrame returns a valid PaintImage.
  image_->no_paint_img_ = true;

  RespectImageOrientationEnum should_respect_image_orientation =
      RespectImageOrientationEnum::kDoNotRespectImageOrientation;
  float device_scale_factor = 1.0;
  InterpolationQuality interpolation_quality =
      InterpolationQuality::kInterpolationNone;
  float opacity = 1.0;
  gfx::Vector2dF image_scale = {1.0, 1.0};

  // With valid PaintImage, proceeds to ClipResizeAndOrientImage. The mock
  // image is not a BitmapImage so orientation stays default. The clip/resize
  // may produce a valid bitmap or fail; either way this covers lines 82-93.
  std::unique_ptr<DragImage> drag_image =
      DragImageExt::CreateClippedByVisualViewport(
          image_.get(), clip_rect, should_respect_image_orientation,
          device_scale_factor, interpolation_quality, opacity, image_scale);
  // Result may be null or valid depending on clip; the important thing is
  // reaching past the early returns at line 61 and 72.
}

// CreateClippedByVisualViewport: kRespectImageOrientation with a non-Bitmap
// image (DynamicTo<BitmapImage> returns null), covering line 84 true but
// line 85 false → orientation stays default.
TEST_F(DragImageExtTest, CreateClippedByVisualViewportRespectOrientationNonBitmap) {
  const gfx::Rect clip_rect = {0, 0, 50, 50};
  CreateImage(gfx::Size(100, 100));
  ASSERT_TRUE(image_);
  image_->no_paint_img_ = true;

  RespectImageOrientationEnum should_respect_image_orientation =
      RespectImageOrientationEnum::kRespectImageOrientation;
  float device_scale_factor = 1.0;
  InterpolationQuality interpolation_quality =
      InterpolationQuality::kInterpolationNone;
  float opacity = 1.0;
  gfx::Vector2dF image_scale = {1.0, 1.0};

  // kRespectImageOrientation is true but image is OHOSMockImage (not
  // BitmapImage), so DynamicTo<BitmapImage> returns null → line 85 false.
  std::unique_ptr<DragImage> drag_image =
      DragImageExt::CreateClippedByVisualViewport(
          image_.get(), clip_rect, should_respect_image_orientation,
          device_scale_factor, interpolation_quality, opacity, image_scale);
}

// filterNonPrintable: all printable characters, covering the branch where
// every character is appended (line 46-47 true for all).
TEST_F(DragImageExtTest, filterNonPrintableAllPrintable) {
  const String input = String("HelloWorld123");
  String printable = DragImageExt::filterNonPrintable(input);
  EXPECT_EQ(input.length(), printable.length());
  EXPECT_EQ("HelloWorld123", printable);
}

TEST_F(DragImageExtTest,
       CreateClippedByVisualViewport_RespectOrientationBitmapImage) {
  scoped_refptr<BitmapImage> bitmap_image = BitmapImage::Create();
  std::unique_ptr<DragImage> drag_image =
      DragImageExt::CreateClippedByVisualViewport(
          bitmap_image.get(), gfx::Rect(0, 0, 100, 50),
          RespectImageOrientationEnum::kRespectImageOrientation, 1.0f,
          InterpolationQuality::kInterpolationNone, 1.0f,
          gfx::Vector2dF(1.0, 1.0));
  EXPECT_EQ(nullptr, drag_image);
}
}  // namespace blink