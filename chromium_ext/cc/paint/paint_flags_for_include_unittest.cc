/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#include <cmath>

#include "arkweb/build/features/features.h"
#include "build/buildflag.h"
#include "cc/paint/color_filter.h"
#include "cc/paint/paint_flags.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkColorFilter.h"

namespace cc {
namespace {

class PaintFlagsForIncludeTest : public testing::Test {
 protected:
  bool IsGray(const SkColor4f& color) const {
    return std::fabs(color.fR - color.fG) < 1e-5f &&
           std::fabs(color.fG - color.fB) < 1e-5f;
  }
};

#if BUILDFLAG(ARKWEB_NIGHT_MODE)

// No color filter: the function must be a no-op.
TEST_F(PaintFlagsForIncludeTest, NoColorFilterIsNoOp) {
  PaintFlags flags;
  ASSERT_FALSE(flags.getColorFilter());

  flags.SetColorFilterWithZeroSaturation();

  EXPECT_FALSE(flags.getColorFilter());
}

// A matrix color filter is replaced by the zero-saturation matrix.
TEST_F(PaintFlagsForIncludeTest, MatrixColorFilterBecomesGray) {
  PaintFlags flags;
  const float identity[20] = {1, 0, 0, 0, 0, 0, 1, 0, 0, 0,
                              0, 0, 1, 0, 0, 0, 0, 0, 1, 0};
  flags.setColorFilter(ColorFilter::MakeMatrix(identity));

  flags.SetColorFilterWithZeroSaturation();

  ASSERT_TRUE(flags.getColorFilter());
  SkColor4f red =
      flags.getColorFilter()->FilterColor(SkColor4f::FromColor(SK_ColorRED));
  EXPECT_TRUE(IsGray(red));
  EXPECT_NEAR(red.fR, 0.213f, 1e-4f);
  EXPECT_NEAR(red.fA, 1.0f, 1e-5f);
}

// A color filter that cannot be expressed as a matrix (asAColorMatrix returns
// false) still ends up with the zero-saturation matrix.
TEST_F(PaintFlagsForIncludeTest, NonMatrixColorFilterBecomesGray) {
  PaintFlags flags;
  flags.setColorFilter(
      ColorFilter::MakeBlend(SkColors::kRed, SkBlendMode::kSrcIn));

  flags.SetColorFilterWithZeroSaturation();

  ASSERT_TRUE(flags.getColorFilter());
  SkColor4f green =
      flags.getColorFilter()->FilterColor(SkColor4f::FromColor(SK_ColorGREEN));
  EXPECT_TRUE(IsGray(green));
  EXPECT_NEAR(green.fG, 0.715f, 1e-4f);
}

// The original matrix is irrelevant: the result is always the zero-saturation
// matrix, which maps pure channels to the luma weights.
TEST_F(PaintFlagsForIncludeTest, ResultIndependentOfOriginalMatrix) {
  PaintFlags flags;
  const float red_scale[20] = {2, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                               0, 0, 0, 0, 0, 0, 0, 0, 1, 0};
  flags.setColorFilter(ColorFilter::MakeMatrix(red_scale));

  flags.SetColorFilterWithZeroSaturation();

  ASSERT_TRUE(flags.getColorFilter());
  SkColor4f blue =
      flags.getColorFilter()->FilterColor(SkColor4f::FromColor(SK_ColorBLUE));
  EXPECT_NEAR(blue.fR, 0.072f, 1e-4f);
  EXPECT_NEAR(blue.fG, 0.072f, 1e-4f);
  EXPECT_NEAR(blue.fB, 0.072f, 1e-4f);
}

#endif  // BUILDFLAG(ARKWEB_NIGHT_MODE)

}  // namespace
}  // namespace cc
