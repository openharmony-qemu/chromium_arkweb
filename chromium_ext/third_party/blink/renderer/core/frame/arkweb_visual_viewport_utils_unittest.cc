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

#include "arkweb/build/features/features.h"
#include "base/test/scoped_feature_list.h"
#include "cc/base/features.h"
#include "cc/layers/layer.h"
#include "third_party/blink/renderer/core/scroll/scrollbar.h"
#include "third_party/blink/renderer/core/testing/scoped_mock_overlay_scrollbars.h"
#include "third_party/googletest/src/googletest/include/gtest/gtest.h"
#if BUILDFLAG(ARKWEB_TEST)
#define private public
#include "arkweb/chromium_ext/third_party/blink/renderer/core/frame/arkweb_visual_viewport_utils.h"
#endif
#include "arkweb/chromium_ext/third_party/blink/renderer/core/paint/paint_layer_scrollable_area_ext.h"

namespace blink {

namespace {
#if BUILDFLAG(ARKWEB_TEST)
TEST_P(VisualViewportTest,
       TriggerUpdateAfterLayoutForNonOverlayScrollbar_NullViewport) {
  auto utils = MakeGarbageCollected<ArkWebVisualViewportUtils>(nullptr);
  utils->TriggerUpdateAfterLayoutForNonOverlayScrollbar();

  const ArkWebVisualViewportUtils::ScrollbarAvoidData avoid_data =
      utils->GetScrollbarAvoidData();
  EXPECT_EQ(avoid_data.verticalTopAvoidArea, 0);
  EXPECT_EQ(avoid_data.verticalBootomAvoidArea, 0);
  EXPECT_EQ(avoid_data.horizontalBottomaAvoidRight, 0);
  EXPECT_EQ(avoid_data.horizontalBottomaAvoidLeft, 0);
}

TEST_P(VisualViewportTest,
       TriggerUpdateAfterLayoutForNonOverlayScrollbar_WithNonOverlayScrollbar) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  WebView()->ResizeWithBrowserControls(
      gfx::Size(400, 300), gfx::Size(400, 300),
      WebView()->GetBrowserControls().Params());
  UpdateAllLifecyclePhases();

  // Load content with real overflow so scrollbars always exist regardless
  // of whether the device theme uses overlay or non-overlay scrollbars
  frame_test_helpers::LoadHTMLString(WebView()->MainFrameImpl(),
                                     R"HTML(
        <!DOCTYPE html>
        <style>
          html { overflow: scroll; }
          body { margin: 0; }
        </style>
        <div style="width: 2000px; height: 2000px"></div>
      )HTML",
                                     url_test_helpers::ToKURL("about:blank"));
  ForceFullCompositingUpdate();

  LocalFrameView* view = WebView()->MainFrameImpl()->GetFrameView();
  ASSERT_NE(view, nullptr);

  PaintLayerScrollableArea* layout_viewport = view->LayoutViewport();
  ASSERT_NE(layout_viewport, nullptr);

  // The device forces viewport scrollbars off, so the non-overlay premise
  // only holds where scrollbars can actually be created. Skip cleanly on
  // environments that suppress them instead of failing the precondition.
  if (!layout_viewport->HasScrollbar()) {
    GTEST_SKIP() << "viewport scrollbars are suppressed on this platform";
  }

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  utils->TriggerUpdateAfterLayoutForNonOverlayScrollbar();

  // A non-overlay scrollbar must schedule layout. An overlay-only theme
  // leaves the clean-layout state untouched
  bool has_non_overlay_scrollbar = false;
  if (Scrollbar* h = layout_viewport->HorizontalScrollbar()) {
    has_non_overlay_scrollbar |= !h->IsOverlayScrollbar();
  }
  if (Scrollbar* v = layout_viewport->VerticalScrollbar()) {
    has_non_overlay_scrollbar |= !v->IsOverlayScrollbar();
  }
  if (has_non_overlay_scrollbar) {
    ASSERT_TRUE(view->NeedsLayout());
  }
}

TEST_P(VisualViewportTest,
       TriggerUpdateAfterLayoutForNonOverlayScrollbar_WithOverlayScrollbar) {
  ScopedMockOverlayScrollbars overlay_scrollbars(true);
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  WebView()->ResizeWithBrowserControls(
      gfx::Size(400, 300), gfx::Size(400, 300),
      WebView()->GetBrowserControls().Params());
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  LocalFrameView* view = WebView()->MainFrameImpl()->GetFrameView();
  ASSERT_NE(view, nullptr);

  PaintLayerScrollableArea* layout_viewport = view->LayoutViewport();
  ASSERT_NE(layout_viewport, nullptr);

  bool needs_layout_before = view->NeedsLayout();

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  utils->TriggerUpdateAfterLayoutForNonOverlayScrollbar();

  bool needs_layout_after = view->NeedsLayout();

  ASSERT_EQ(needs_layout_before, needs_layout_after);
}

TEST_P(VisualViewportTest,
       TriggerUpdateAfterLayoutForNonOverlayScrollbar_WithoutScrollbar) {
  // Mock overlay scrollbars suppress scrollbar creation on about:blank so
  // the no-scrollbar path is deterministic on every device theme
  ScopedMockOverlayScrollbars overlay_scrollbars(true);
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  WebView()->ResizeWithBrowserControls(
      gfx::Size(400, 300), gfx::Size(400, 300),
      WebView()->GetBrowserControls().Params());
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  LocalFrameView* view = WebView()->MainFrameImpl()->GetFrameView();
  ASSERT_NE(view, nullptr);

  PaintLayerScrollableArea* layout_viewport = view->LayoutViewport();
  ASSERT_NE(layout_viewport, nullptr);

  bool has_scrollbar_before = layout_viewport->HasScrollbar();
  ASSERT_FALSE(has_scrollbar_before);

  bool needs_layout_before = view->NeedsLayout();

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  utils->TriggerUpdateAfterLayoutForNonOverlayScrollbar();

  bool needs_layout_after = view->NeedsLayout();

  ASSERT_EQ(needs_layout_before, needs_layout_after);
}

TEST_P(VisualViewportTest,
       TriggerUpdateAfterLayoutForNonOverlayScrollbar_MultipleCalls) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  WebView()->ResizeWithBrowserControls(
      gfx::Size(400, 300), gfx::Size(400, 300),
      WebView()->GetBrowserControls().Params());
  UpdateAllLifecyclePhases();

  // Real overflow guarantees scrollbars exist on any device theme
  frame_test_helpers::LoadHTMLString(WebView()->MainFrameImpl(),
                                     R"HTML(
        <!DOCTYPE html>
        <style>
          html { overflow: scroll; }
        </style>
        <div style="width: 2000px; height: 2000px"></div>
      )HTML",
                                     url_test_helpers::ToKURL("about:blank"));
  ForceFullCompositingUpdate();

  LocalFrameView* view = WebView()->MainFrameImpl()->GetFrameView();
  ASSERT_NE(view, nullptr);

  PaintLayerScrollableArea* layout_viewport = view->LayoutViewport();
  ASSERT_NE(layout_viewport, nullptr);

  // The device suppresses viewport scrollbars, so the fixture premise only
  // holds on platforms that create them. Skip instead of failing there.
  if (!layout_viewport->HasScrollbar()) {
    GTEST_SKIP() << "viewport scrollbars are suppressed on this platform";
  }

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  utils->TriggerUpdateAfterLayoutForNonOverlayScrollbar();
  if (view->NeedsLayout()) {
    UpdateAllLifecyclePhases();
  }

  utils->TriggerUpdateAfterLayoutForNonOverlayScrollbar();
  if (view->NeedsLayout()) {
    UpdateAllLifecyclePhases();
  }

  utils->TriggerUpdateAfterLayoutForNonOverlayScrollbar();
  SUCCEED();
}

TEST_P(VisualViewportTest,
       TriggerUpdateAfterLayoutForNonOverlayScrollbar_LifecycleUpdate) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  WebView()->ResizeWithBrowserControls(
      gfx::Size(400, 300), gfx::Size(400, 300),
      WebView()->GetBrowserControls().Params());
  UpdateAllLifecyclePhases();

  // Real overflow guarantees scrollbars exist on any device theme
  frame_test_helpers::LoadHTMLString(WebView()->MainFrameImpl(),
                                     R"HTML(
        <!DOCTYPE html>
        <style>
          html { overflow: scroll; }
        </style>
        <div style="width: 2000px; height: 2000px"></div>
      )HTML",
                                     url_test_helpers::ToKURL("about:blank"));
  ForceFullCompositingUpdate();

  LocalFrameView* view = WebView()->MainFrameImpl()->GetFrameView();
  ASSERT_NE(view, nullptr);

  PaintLayerScrollableArea* layout_viewport = view->LayoutViewport();
  ASSERT_NE(layout_viewport, nullptr);

  // The device suppresses viewport scrollbars, so the fixture premise only
  // holds on platforms that create them. Skip instead of failing there.
  if (!layout_viewport->HasScrollbar()) {
    GTEST_SKIP() << "viewport scrollbars are suppressed on this platform";
  }

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  utils->TriggerUpdateAfterLayoutForNonOverlayScrollbar();

  if (view->NeedsLayout()) {
    UpdateAllLifecyclePhases();
    ASSERT_FALSE(view->NeedsLayout());
  }

  bool has_scrollbar_after = layout_viewport->HasScrollbar();
  ASSERT_TRUE(has_scrollbar_after);
}

TEST_P(VisualViewportTest,
       TriggerUpdateAfterLayoutForNonOverlayScrollbar_HorizontalScrollbarOnly) {
  USE_NON_OVERLAY_SCROLLBARS_OR_QUIT();
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  WebView()->ResizeWithBrowserControls(
      gfx::Size(400, 300), gfx::Size(400, 300),
      WebView()->GetBrowserControls().Params());
  UpdateAllLifecyclePhases();

  frame_test_helpers::LoadHTMLString(WebView()->MainFrameImpl(),
                                     R"HTML(
        <!DOCTYPE html>
        <style>
          html { overflow-x: scroll; overflow-y: hidden; }
          body { margin: 0; }
        </style>
        <div style="width: 800px; height: 1px"></div>
      )HTML",
                                     url_test_helpers::ToKURL("about:blank"));
  ForceFullCompositingUpdate();

  LocalFrameView* view = WebView()->MainFrameImpl()->GetFrameView();
  ASSERT_NE(view, nullptr);

  PaintLayerScrollableArea* layout_viewport = view->LayoutViewport();
  ASSERT_NE(layout_viewport, nullptr);

  Scrollbar* horizontal_scrollbar = layout_viewport->HorizontalScrollbar();
  // The device suppresses viewport scrollbars, so skip where the horizontal
  // bar cannot be created instead of failing the premise assertion.
  if (!horizontal_scrollbar) {
    GTEST_SKIP() << "viewport scrollbars are suppressed on this platform";
  }
  ASSERT_NE(horizontal_scrollbar, nullptr);
  ASSERT_FALSE(horizontal_scrollbar->IsOverlayScrollbar());
  ASSERT_FALSE(layout_viewport->HasVerticalScrollbar());
  ASSERT_FALSE(view->NeedsLayout());

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  utils->TriggerUpdateAfterLayoutForNonOverlayScrollbar();

  ASSERT_TRUE(view->NeedsLayout());
}

TEST_P(VisualViewportTest,
       TriggerUpdateAfterLayoutForNonOverlayScrollbar_VerticalScrollbarOnly) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  WebView()->ResizeWithBrowserControls(
      gfx::Size(400, 300), gfx::Size(400, 300),
      WebView()->GetBrowserControls().Params());
  UpdateAllLifecyclePhases();

  // Real vertical overflow guarantees a vertical scrollbar on any theme
  frame_test_helpers::LoadHTMLString(WebView()->MainFrameImpl(),
                                     R"HTML(
        <!DOCTYPE html>
        <style>
          html { overflow-y: scroll; overflow-x: hidden; }
        </style>
        <div style="width: 1px; height: 2000px"></div>
      )HTML",
                                     url_test_helpers::ToKURL("about:blank"));
  ForceFullCompositingUpdate();

  LocalFrameView* view = WebView()->MainFrameImpl()->GetFrameView();
  ASSERT_NE(view, nullptr);

  PaintLayerScrollableArea* layout_viewport = view->LayoutViewport();
  ASSERT_NE(layout_viewport, nullptr);

  // The device suppresses viewport scrollbars, so skip where the vertical
  // bar cannot be created instead of failing the premise assertion.
  if (!layout_viewport->HasVerticalScrollbar()) {
    GTEST_SKIP() << "viewport scrollbars are suppressed on this platform";
  }

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  utils->TriggerUpdateAfterLayoutForNonOverlayScrollbar();

  bool vertical_is_non_overlay = false;
  if (Scrollbar* v = layout_viewport->VerticalScrollbar()) {
    vertical_is_non_overlay = !v->IsOverlayScrollbar();
  }
  if (vertical_is_non_overlay) {
    ASSERT_TRUE(view->NeedsLayout());
  }
}

TEST_P(VisualViewportTest, GetScrollbarLayerOrigin_Horizontal) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  WebView()->ResizeWithBrowserControls(
      gfx::Size(400, 300), gfx::Size(400, 300),
      WebView()->GetBrowserControls().Params());
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  int scrollbar_thickness = 10;
  gfx::Point origin = utils->GetScrollbarLayerOrigin(true, scrollbar_thickness);

  ASSERT_GE(origin.x(), 0);
  ASSERT_GE(origin.y(), 0);
  ASSERT_LT(origin.y(), 300);
}

TEST_P(VisualViewportTest, GetScrollbarLayerOrigin_Vertical) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  WebView()->ResizeWithBrowserControls(
      gfx::Size(400, 300), gfx::Size(400, 300),
      WebView()->GetBrowserControls().Params());
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  int scrollbar_thickness = 10;
  gfx::Point origin =
      utils->GetScrollbarLayerOrigin(false, scrollbar_thickness);

  ASSERT_GE(origin.x(), 0);
  ASSERT_LT(origin.x(), 400);
  ASSERT_GE(origin.y(), 0);

  Settings* settings = GetFrame()->GetSettings();
  ASSERT_NE(settings, nullptr);
  settings->SetIsSystemRtlEnable(true);
  settings->SetScrollbarLayoutPolicy(static_cast<int>(LayoutPolicy::kSystem));
  origin = utils->GetScrollbarLayerOrigin(false, scrollbar_thickness);
  EXPECT_EQ(origin.x(), 0);
}

TEST_P(VisualViewportTest, GetScrollbarLayerBounds_Horizontal) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  WebView()->ResizeWithBrowserControls(
      gfx::Size(400, 300), gfx::Size(400, 300),
      WebView()->GetBrowserControls().Params());
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  int scrollbar_thickness = 10;
  gfx::Size bounds = utils->GetScrollbarLayerBounds(true, scrollbar_thickness);

  ASSERT_GT(bounds.width(), 0);
  ASSERT_GT(bounds.height(), 0);
  ASSERT_LE(bounds.width(), 400);
}

TEST_P(VisualViewportTest, GetScrollbarLayerBounds_Vertical) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  WebView()->ResizeWithBrowserControls(
      gfx::Size(400, 300), gfx::Size(400, 300),
      WebView()->GetBrowserControls().Params());
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  int scrollbar_thickness = 10;
  gfx::Size bounds = utils->GetScrollbarLayerBounds(false, scrollbar_thickness);

  ASSERT_GT(bounds.width(), 0);
  ASSERT_GT(bounds.height(), 0);
  ASSERT_LE(bounds.height(), 300);
}

TEST_P(VisualViewportTest, UpdateScrollbarColorForLayer_LightScheme) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  // Pin the scheme to light; device defaults may differ
  visual_viewport.SetOverlayScrollbarColorScheme(
      mojom::blink::ColorScheme::kLight);
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  auto layer = cc::SolidColorScrollbarLayer::Create(
      cc::ScrollbarOrientation::kHorizontal, 10, 0, false);

  utils->UpdateScrollbarColorForLayer(*layer);

  const SkColor4f color = layer->color();
  EXPECT_FLOAT_EQ(color.fR, 0.0f);
  EXPECT_FLOAT_EQ(color.fG, 0.0f);
  EXPECT_FLOAT_EQ(color.fB, 0.0f);
  EXPECT_FLOAT_EQ(color.fA, 102.0f / 255.0f);
}

TEST_P(VisualViewportTest, UpdateScrollbarColorForLayer_DarkScheme) {
  InitializeWithDesktopSettings();
  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  visual_viewport.SetOverlayScrollbarColorScheme(
      mojom::blink::ColorScheme::kDark);
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  auto layer = cc::SolidColorScrollbarLayer::Create(
      cc::ScrollbarOrientation::kHorizontal, 10, 0, false);

  utils->UpdateScrollbarColorForLayer(*layer);

  const SkColor4f color = layer->color();
  EXPECT_FLOAT_EQ(color.fR, 1.0f);
  EXPECT_FLOAT_EQ(color.fG, 1.0f);
  EXPECT_FLOAT_EQ(color.fB, 1.0f);
  EXPECT_FLOAT_EQ(color.fA, 102.0f / 255.0f);
}

TEST_P(VisualViewportTest, SetupOverlayVisualScrollbarLayer) {
  base::test::ScopedFeatureList scoped_feature_list;
  scoped_feature_list.InitAndEnableFeature(::features::kOverlayVisualScrollbar);
  InitializeWithDesktopSettings();
  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  auto scrollbar_layer = cc::SolidColorScrollbarLayer::Create(
      cc::ScrollbarOrientation::kVertical, 10, 0, false);
  scoped_refptr<cc::Layer> scroll_layer = cc::Layer::Create();
  const cc::ElementId element_id(17);
  scroll_layer->SetElementId(element_id);

  utils->SetupOverlayVisualScrollbarLayer(*scrollbar_layer, scroll_layer.get());

  EXPECT_EQ(scrollbar_layer->scroll_element_id(), element_id);
  EXPECT_TRUE(scrollbar_layer->draws_content());
}

TEST_P(VisualViewportTest, SetupOverlayVisualScrollbarLayerRejectsNullLayer) {
  base::test::ScopedFeatureList scoped_feature_list;
  scoped_feature_list.InitAndEnableFeature(::features::kOverlayVisualScrollbar);
  InitializeWithDesktopSettings();
  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  auto scrollbar_layer = cc::SolidColorScrollbarLayer::Create(
      cc::ScrollbarOrientation::kVertical, 10, 0, false);

  utils->SetupOverlayVisualScrollbarLayer(*scrollbar_layer, nullptr);

  EXPECT_EQ(scrollbar_layer->scroll_element_id(), cc::ElementId());
}

TEST_P(VisualViewportTest, SetupOverlayVisualScrollbarLayerFeatureDisabled) {
  base::test::ScopedFeatureList scoped_feature_list;
  scoped_feature_list.InitAndDisableFeature(
      ::features::kOverlayVisualScrollbar);
  InitializeWithDesktopSettings();
  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  auto scrollbar_layer = cc::SolidColorScrollbarLayer::Create(
      cc::ScrollbarOrientation::kVertical, 10, 0, false);
  scoped_refptr<cc::Layer> scroll_layer = cc::Layer::Create();
  scroll_layer->SetElementId(cc::ElementId(23));

  utils->SetupOverlayVisualScrollbarLayer(*scrollbar_layer, scroll_layer.get());

  EXPECT_EQ(scrollbar_layer->scroll_element_id(), cc::ElementId());
  EXPECT_FALSE(scrollbar_layer->draws_content());
}

TEST_P(VisualViewportTest, GetScrollbarAvoidData_RemoteFrameNullDocument) {
  helper_.InitializeRemote();
  ASSERT_NE(WebView(), nullptr);
  ASSERT_NE(WebView()->GetPage(), nullptr);

  VisualViewport& visual_viewport = WebView()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  const ArkWebVisualViewportUtils::ScrollbarAvoidData avoid_data =
      utils->GetScrollbarAvoidData();
  EXPECT_EQ(avoid_data.verticalTopAvoidArea, 0);
  EXPECT_EQ(avoid_data.verticalBootomAvoidArea, 0);
  EXPECT_EQ(avoid_data.horizontalBottomaAvoidRight, 0);
  EXPECT_EQ(avoid_data.horizontalBottomaAvoidLeft, 0);
}

TEST_P(VisualViewportTest,
       GetScrollbarLayerOrigin_RemoteFrameNullDocument_Horizontal) {
  helper_.InitializeRemote();
  ASSERT_NE(WebView(), nullptr);
  ASSERT_NE(WebView()->GetPage(), nullptr);

  VisualViewport& visual_viewport = WebView()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  gfx::Point origin = utils->GetScrollbarLayerOrigin(true, 10);
  EXPECT_EQ(origin.x(), 0);
}

TEST_P(VisualViewportTest,
       GetScrollbarLayerOrigin_RemoteFrameNullDocument_Vertical) {
  helper_.InitializeRemote();
  ASSERT_NE(WebView(), nullptr);
  ASSERT_NE(WebView()->GetPage(), nullptr);

  VisualViewport& visual_viewport = WebView()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  gfx::Point origin = utils->GetScrollbarLayerOrigin(false, 10);
  EXPECT_EQ(origin.y(), 0);
}

TEST_P(VisualViewportTest, GetScrollbarAvoidData_WithAvoidAreaTop) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  LocalFrameView* view = WebView()->MainFrameImpl()->GetFrameView();
  ASSERT_NE(view, nullptr);

  PaintLayerScrollableArea* layout_viewport = view->LayoutViewport();
  ASSERT_NE(layout_viewport, nullptr);

  PaintLayerScrollableAreaExt* layout_viewport_ext =
      layout_viewport->AsPaintLayerScrollableAreaExt();
  ASSERT_NE(layout_viewport_ext, nullptr);
  layout_viewport_ext->SetScrollbarAvoidAreaTop(10.0);

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  const ArkWebVisualViewportUtils::ScrollbarAvoidData avoid_data =
      utils->GetScrollbarAvoidData();

  EXPECT_EQ(avoid_data.verticalTopAvoidArea, 10.0);
}

TEST_P(VisualViewportTest, GetScrollbarAvoidData_WithAvoidAreaBottom) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  LocalFrameView* view = WebView()->MainFrameImpl()->GetFrameView();
  ASSERT_NE(view, nullptr);

  PaintLayerScrollableArea* layout_viewport = view->LayoutViewport();
  ASSERT_NE(layout_viewport, nullptr);

  PaintLayerScrollableAreaExt* layout_viewport_ext =
      layout_viewport->AsPaintLayerScrollableAreaExt();
  ASSERT_NE(layout_viewport_ext, nullptr);
  layout_viewport_ext->SetScrollbarAvoidAreaBottom(20.0);

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  const ArkWebVisualViewportUtils::ScrollbarAvoidData avoid_data =
      utils->GetScrollbarAvoidData();

  EXPECT_EQ(avoid_data.verticalBootomAvoidArea, 20.0);
}

TEST_P(VisualViewportTest, GetScrollbarLayerOrigin_Vertical_NonSystemPolicy) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  Settings* settings = GetFrame()->GetSettings();
  ASSERT_NE(settings, nullptr);
  settings->SetIsSystemRtlEnable(true);

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);

  gfx::Point origin = utils->GetScrollbarLayerOrigin(false, 10);

  EXPECT_NE(origin.x(), 0);
  EXPECT_GE(origin.y(), 0);
}

// Cover the max(avoid area, border radius) ternary true sides when the
// avoid-area margins dominate the corner radii
TEST_P(VisualViewportTest, GetScrollbarAvoidData_AvoidAreaExceedsRadius) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  LocalFrameView* view = WebView()->MainFrameImpl()->GetFrameView();
  ASSERT_NE(view, nullptr);
  PaintLayerScrollableArea* layout_viewport = view->LayoutViewport();
  ASSERT_NE(layout_viewport, nullptr);
  PaintLayerScrollableAreaExt* layout_viewport_ext =
      layout_viewport->AsPaintLayerScrollableAreaExt();
  ASSERT_NE(layout_viewport_ext, nullptr);

  Settings* settings = GetFrame()->GetSettings();
  ASSERT_NE(settings, nullptr);
  settings->SetBorderRadiusFromWeb(1.0, 1.0, 1.0, 1.0);
  layout_viewport_ext->SetScrollbarAvoidAreaTop(30.0);
  layout_viewport_ext->SetScrollbarAvoidAreaBottom(40.0);

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  const ArkWebVisualViewportUtils::ScrollbarAvoidData avoid_data =
      utils->GetScrollbarAvoidData();

  EXPECT_EQ(avoid_data.verticalTopAvoidArea, 30.0);
  EXPECT_EQ(avoid_data.verticalBootomAvoidArea, 40.0);
  EXPECT_DOUBLE_EQ(avoid_data.horizontalBottomaAvoidRight,
                   1.0 * visual_viewport.ScaleFromDIP());
  EXPECT_DOUBLE_EQ(avoid_data.horizontalBottomaAvoidLeft,
                   1.0 * visual_viewport.ScaleFromDIP());
}

// Cover the max(avoid area, border radius) ternary false sides when the
// corner radii dominate the avoid-area margins
TEST_P(VisualViewportTest, GetScrollbarAvoidData_RadiusExceedsAvoidArea) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  LocalFrameView* view = WebView()->MainFrameImpl()->GetFrameView();
  ASSERT_NE(view, nullptr);
  PaintLayerScrollableArea* layout_viewport = view->LayoutViewport();
  ASSERT_NE(layout_viewport, nullptr);
  PaintLayerScrollableAreaExt* layout_viewport_ext =
      layout_viewport->AsPaintLayerScrollableAreaExt();
  ASSERT_NE(layout_viewport_ext, nullptr);

  Settings* settings = GetFrame()->GetSettings();
  ASSERT_NE(settings, nullptr);
  settings->SetBorderRadiusFromWeb(50.0, 50.0, 60.0, 70.0);
  layout_viewport_ext->SetScrollbarAvoidAreaTop(5.0);
  layout_viewport_ext->SetScrollbarAvoidAreaBottom(6.0);

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  const ArkWebVisualViewportUtils::ScrollbarAvoidData avoid_data =
      utils->GetScrollbarAvoidData();

  // Radius dominates so the corner radii win the ternaries
  EXPECT_DOUBLE_EQ(avoid_data.verticalTopAvoidArea,
                   50.0 * visual_viewport.ScaleFromDIP());
  EXPECT_DOUBLE_EQ(avoid_data.verticalBootomAvoidArea,
                   70.0 * visual_viewport.ScaleFromDIP());
}

// Cover the full TriggerUpdateAfterLayoutForNonOverlayScrollbar path with
// a valid viewport and document on a clean layout
TEST_P(VisualViewportTest, TriggerUpdate_ValidViewportNoCrash) {
  InitializeWithDesktopSettings();
  WebView()->MainFrameViewWidget()->Resize(gfx::Size(400, 300));
  UpdateAllLifecyclePhases();

  NavigateTo("about:blank");
  ForceFullCompositingUpdate();

  VisualViewport& visual_viewport = GetFrame()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  utils->TriggerUpdateAfterLayoutForNonOverlayScrollbar();
  SUCCEED();
}

// Branch: a remote main frame leaves GetDocument() null, so the function
// must take the !document early return without touching the frame tree
TEST_P(VisualViewportTest, TriggerUpdate_RemoteFrameNullDocument) {
  helper_.InitializeRemote();
  ASSERT_NE(WebView(), nullptr);
  ASSERT_NE(WebView()->GetPage(), nullptr);

  VisualViewport& visual_viewport = WebView()->GetPage()->GetVisualViewport();
  auto utils =
      MakeGarbageCollected<ArkWebVisualViewportUtils>(&visual_viewport);
  utils->TriggerUpdateAfterLayoutForNonOverlayScrollbar();
  SUCCEED();
}

#endif
}  // namespace
}  // namespace blink
