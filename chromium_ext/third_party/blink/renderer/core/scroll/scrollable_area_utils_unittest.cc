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

#include "arkweb/chromium_ext/third_party/blink/renderer/core/scroll/scrollable_area_utils.h"

#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/mojom/frame/color_scheme.mojom-blink.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/paint/paint_layer_scrollable_area.h"
#include "third_party/blink/renderer/core/testing/sim/sim_request.h"
#include "third_party/blink/renderer/core/testing/sim/sim_test.h"
#include "third_party/skia/include/core/SkColor.h"

namespace blink {

class ScrollableAreaUtilsTest : public SimTest {};

// Cover SetScrollbarColor line 29 true branch
// colorValue != scrollbar_color_, update color
TEST_F(ScrollableAreaUtilsTest, SetScrollbarColorUpdates) {
  WebView().MainFrameViewWidget()->Resize(gfx::Size(200, 200));
  SimRequest request("https://example.com/test.html", "text/html");
  LoadURL("https://example.com/test.html");
  request.Complete(R"HTML(
    <!DOCTYPE html>
    <style>
      body { overflow: scroll; }
      .big { height: 2000px; }
    </style>
    <div class='big'></div>
  )HTML");
  Compositor().BeginFrame();

  auto* scrollable_area =
      GetDocument().View()->LayoutViewport();
  ASSERT_TRUE(scrollable_area);
  auto* utils = scrollable_area->GetUtils();
  ASSERT_TRUE(utils);

  utils->SetScrollbarColor(SK_ColorRED);
  EXPECT_EQ(utils->GetScrollBarColor(), SK_ColorRED);
}

// Cover SetScrollbarColor line 29 false branch
// colorValue == scrollbar_color_, no update
TEST_F(ScrollableAreaUtilsTest, SetScrollbarColorSameValueNoUpdate) {
  WebView().MainFrameViewWidget()->Resize(gfx::Size(200, 200));
  SimRequest request("https://example.com/test.html", "text/html");
  LoadURL("https://example.com/test.html");
  request.Complete(R"HTML(
    <!DOCTYPE html>
    <style>
      body { overflow: scroll; }
      .big { height: 2000px; }
    </style>
    <div class='big'></div>
  )HTML");
  Compositor().BeginFrame();

  auto* scrollable_area =
      GetDocument().View()->LayoutViewport();
  ASSERT_TRUE(scrollable_area);
  auto* utils = scrollable_area->GetUtils();
  ASSERT_TRUE(utils);

  utils->SetScrollbarColor(SK_ColorBLUE);
  EXPECT_EQ(utils->GetScrollBarColor(), SK_ColorBLUE);
  utils->SetScrollbarColor(SK_ColorBLUE);
  EXPECT_EQ(utils->GetScrollBarColor(), SK_ColorBLUE);
}

// Cover SetOverlayScrollbarColor line 40 true branch
// overlay_scrollbar_color_scheme__ == kLight, set SK_ColorBLACK
TEST_F(ScrollableAreaUtilsTest, SetOverlayScrollbarColorLightScheme) {
  WebView().MainFrameViewWidget()->Resize(gfx::Size(200, 200));
  SimRequest request("https://example.com/test.html", "text/html");
  LoadURL("https://example.com/test.html");
  request.Complete(R"HTML(
    <!DOCTYPE html>
    <style>
      body { overflow: overlay; }
      .big { height: 2000px; }
    </style>
    <div class='big'></div>
  )HTML");
  Compositor().BeginFrame();

  auto* scrollable_area =
      GetDocument().View()->LayoutViewport();
  ASSERT_TRUE(scrollable_area);
  auto* utils = scrollable_area->GetUtils();
  ASSERT_TRUE(utils);

  scrollable_area->SetOverlayScrollbarColorScheme(
      mojom::blink::ColorScheme::kLight);
  utils->SetOverlayScrollbarColor();
  EXPECT_EQ(utils->GetScrollBarColor(), SK_ColorBLACK);
}

// Cover SetOverlayScrollbarColor line 44 else branch
// overlay_scrollbar_color_scheme__ != kLight, set SK_ColorWHITE
// Background black forces RecalculateOverlayScrollbarColorScheme to pick kDark
// during BeginFrame, so the else branch sets SK_ColorWHITE
TEST_F(ScrollableAreaUtilsTest, SetOverlayScrollbarColorDarkScheme) {
  WebView().MainFrameViewWidget()->Resize(gfx::Size(200, 200));
  SimRequest request("https://example.com/test.html", "text/html");
  LoadURL("https://example.com/test.html");
  request.Complete(R"HTML(
    <!DOCTYPE html>
    <style>
      body { overflow: overlay; background: black; }
      .big { height: 2000px; }
    </style>
    <div class='big'></div>
  )HTML");
  Compositor().BeginFrame();

  auto* scrollable_area =
      GetDocument().View()->LayoutViewport();
  ASSERT_TRUE(scrollable_area);
  auto* utils = scrollable_area->GetUtils();
  ASSERT_TRUE(utils);

  scrollable_area->SetOverlayScrollbarColorScheme(
      mojom::blink::ColorScheme::kDark);
  utils->SetOverlayScrollbarColor();
  EXPECT_EQ(utils->GetScrollBarColor(), SK_ColorWHITE);
}

// Cover GetScrollable line 57-67
// LayoutBox and Frame valid, GetScrollable() returns true
TEST_F(ScrollableAreaUtilsTest, GetScrollableReturnsTrue) {
  WebView().MainFrameViewWidget()->Resize(gfx::Size(200, 200));
  SimRequest request("https://example.com/test.html", "text/html");
  LoadURL("https://example.com/test.html");
  request.Complete(R"HTML(
    <!DOCTYPE html>
    <style>
      body { overflow: scroll; }
      .big { height: 2000px; }
    </style>
    <div class='big'></div>
  )HTML");
  Compositor().BeginFrame();

  auto* scrollable_area =
      GetDocument().View()->LayoutViewport();
  ASSERT_TRUE(scrollable_area);
  auto* utils = scrollable_area->GetUtils();
  ASSERT_TRUE(utils);

  EXPECT_TRUE(utils->GetScrollable());
}

}  // namespace blink
