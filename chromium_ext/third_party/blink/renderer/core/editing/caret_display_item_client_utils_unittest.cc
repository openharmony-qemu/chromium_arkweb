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
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/web/web_settings.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/document_lifecycle.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/editing/caret_display_item_client.h"
#include "third_party/blink/renderer/core/exported/web_view_impl.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/layout/layout_block.h"
#include "third_party/blink/renderer/core/layout/layout_block_flow.h"
#include "third_party/blink/renderer/core/page/chrome_client.h"
#include "third_party/blink/renderer/core/testing/core_unit_test_helper.h"
#include "third_party/blink/renderer/platform/graphics/graphics_context.h"
#include "third_party/blink/renderer/platform/graphics/paint/paint_controller.h"
#include "third_party/blink/renderer/core/frame/settings.h"
#include "third_party/blink/renderer/core/page/page.h"
#include "third_party/blink/renderer/platform/graphics/color.h"

namespace blink {

#if BUILDFLAG(ARKWEB_MENU)

class CaretDisplayItemClientUtilsTest : public RenderingTest {};

TEST_F(CaretDisplayItemClientUtilsTest,
       GetBlinkCaretRectRejectsNullLayoutBlock) {
  PaintController paint_controller;
  GraphicsContext context(paint_controller);
  context.BeginRecording();
  auto* utils = MakeGarbageCollected<CaretDisplayItemClientUtils>(nullptr);

  EXPECT_FALSE(utils->GetBlinkCaretRect(context, gfx::Rect(0, 0, 1, 10),
                                        nullptr, Color::kBlack));
  context.EndRecording();
}

TEST_F(CaretDisplayItemClientUtilsTest, RejectsLayoutBlockWithoutFrameView) {
  Document* detached_document =
      Document::CreateForTest(*GetDocument().GetExecutionContext());
  // Constructing a LayoutObject with a non-null Node requires its document to
  // have a FrameView. Use the anonymous factory so this detached-document case
  // reaches the utility's null-FrameView guard instead of crashing here.
  auto* layout_block =
      LayoutBlockFlow::CreateAnonymous(detached_document, nullptr);
  // A frame-less test document remains kInactive, but destroying its layout
  // objects requires the document to have entered teardown.
  detached_document->Lifecycle().AdvanceTo(DocumentLifecycle::kStopping);
  ASSERT_EQ(layout_block->GetFrameView(), nullptr);
  auto* utils = MakeGarbageCollected<CaretDisplayItemClientUtils>(nullptr);

  PaintController paint_controller;
  GraphicsContext context(paint_controller);
  context.BeginRecording();
  EXPECT_FALSE(utils->GetBlinkCaretRect(context, gfx::Rect(0, 0, 1, 10),
                                        layout_block, Color::kBlack));
  context.EndRecording();
  EXPECT_FALSE(utils->IsViewportScale(layout_block));

  layout_block->Destroy();
}

TEST_F(CaretDisplayItemClientUtilsTest, GetBlinkCaretRectPaintsActiveViewport) {
  SetBodyContent("<div id=editable contenteditable>text</div>");
  UpdateAllLifecyclePhasesForTest();
  auto* element = GetDocument().getElementById(AtomicString("editable"));
  ASSERT_NE(element, nullptr);
  auto* layout_block = DynamicTo<LayoutBlock>(element->GetLayoutObject());
  ASSERT_NE(layout_block, nullptr);
  PaintController paint_controller;
  GraphicsContext context(paint_controller);
  context.BeginRecording();
  auto* utils = MakeGarbageCollected<CaretDisplayItemClientUtils>(nullptr);

  EXPECT_TRUE(utils->GetBlinkCaretRect(context, gfx::Rect(0, 0, 1, 10),
                                       layout_block, Color::kBlack));
  context.EndRecording();
}

TEST_F(CaretDisplayItemClientUtilsTest, IsViewportScaleRejectsNullLayoutBlock) {
  auto* utils = MakeGarbageCollected<CaretDisplayItemClientUtils>(nullptr);

  EXPECT_FALSE(utils->IsViewportScale(nullptr));
}

TEST_F(CaretDisplayItemClientUtilsTest, IsViewportScaleReportsScaleEnd) {
  SetBodyContent("<div id=editable contenteditable>text</div>");
  UpdateAllLifecyclePhasesForTest();
  auto* element = GetDocument().getElementById(AtomicString("editable"));
  ASSERT_NE(element, nullptr);
  auto* layout_block = DynamicTo<LayoutBlock>(element->GetLayoutObject());
  ASSERT_NE(layout_block, nullptr);
  LocalFrameView* frame_view = layout_block->GetFrameView();
  ASSERT_NE(frame_view, nullptr);
  ASSERT_NE(frame_view->GetChromeClient(), nullptr);
  WebView* web_view = frame_view->GetChromeClient()->GetWebView();
  ASSERT_NE(web_view, nullptr);
  WebSettings* settings = web_view->GetSettings();
  ASSERT_NE(settings, nullptr);
  auto* utils = MakeGarbageCollected<CaretDisplayItemClientUtils>(nullptr);

  settings->SetViewportScaleState(true);
  EXPECT_FALSE(utils->IsViewportScale(layout_block));
  EXPECT_FALSE(settings->IsViewportScale());
  EXPECT_TRUE(utils->IsViewportScale(layout_block));
  EXPECT_FALSE(utils->IsViewportScale(layout_block));
}

#endif  // BUILDFLAG(ARKWEB_MENU)

#if BUILDFLAG(ARKWEB_CARET_COLOR)

// ResolveCaretColor is guarded by ARKWEB_CARET_COLOR. These cases cover the
// three early-return branches and the override path.

TEST_F(CaretDisplayItemClientUtilsTest, ResolveCaretColorNullLayoutBlockReturnsCss) {
  auto* utils = MakeGarbageCollected<CaretDisplayItemClientUtils>(nullptr);
  Color css_color(0xFF, 0x00, 0x00);
  EXPECT_EQ(utils->ResolveCaretColor(css_color, nullptr), css_color);
}

TEST_F(CaretDisplayItemClientUtilsTest,
       ResolveCaretColorLayoutBlockWithoutFrameViewReturnsCss) {
  Document* detached_document =
      Document::CreateForTest(*GetDocument().GetExecutionContext());
  auto* layout_block =
      LayoutBlockFlow::CreateAnonymous(detached_document, nullptr);
  detached_document->Lifecycle().AdvanceTo(DocumentLifecycle::kStopping);
  ASSERT_EQ(layout_block->GetFrameView(), nullptr);

  auto* utils = MakeGarbageCollected<CaretDisplayItemClientUtils>(nullptr);
  Color css_color(0x00, 0xFF, 0x00);
  EXPECT_EQ(utils->ResolveCaretColor(css_color, layout_block), css_color);

  layout_block->Destroy();
}

TEST_F(CaretDisplayItemClientUtilsTest,
       ResolveCaretColorZeroApiValuePreservesCssColor) {
  SetBodyContent("<div id=editable contenteditable>text</div>");
  UpdateAllLifecyclePhasesForTest();
  // Use LayoutView (a LayoutBlock subclass) for reliable cross-platform
  // access; the contenteditable div's LayoutObject type varies on device.
  auto* layout_block = GetDocument().GetLayoutView();
  ASSERT_NE(layout_block, nullptr);
  ASSERT_NE(layout_block->GetFrameView(), nullptr);
  ASSERT_NE(GetDocument().GetPage(), nullptr);

  // Caret color API value defaults to 0 (unset); CSS cascade result must win.
  Settings& settings = GetDocument().GetPage()->GetSettings();
  settings.SetCaretColor(0);

  auto* utils = MakeGarbageCollected<CaretDisplayItemClientUtils>(nullptr);
  Color css_color(0x12, 0x34, 0x56);
  EXPECT_EQ(utils->ResolveCaretColor(css_color, layout_block), css_color);
}

TEST_F(CaretDisplayItemClientUtilsTest,
       ResolveCaretColorNonZeroApiValueOverridesCssColor) {
  SetBodyContent("<div id=editable contenteditable>text</div>");
  UpdateAllLifecyclePhasesForTest();
  auto* layout_block = GetDocument().GetLayoutView();
  ASSERT_NE(layout_block, nullptr);
  ASSERT_NE(GetDocument().GetPage(), nullptr);

  // A non-zero API value must override the CSS cascade result.
  const uint32_t kApiColor = 0xFFAABBCCu;
  Settings& settings = GetDocument().GetPage()->GetSettings();
  settings.SetCaretColor(kApiColor);

  auto* utils = MakeGarbageCollected<CaretDisplayItemClientUtils>(nullptr);
  Color css_color(0x00, 0x00, 0x00);
  Color expected = Color::FromSkColor(static_cast<SkColor>(kApiColor));
  EXPECT_EQ(utils->ResolveCaretColor(css_color, layout_block), expected);

  // Reset to 0 to avoid leaking state into subsequent tests sharing the page.
  settings.SetCaretColor(0);
}

#endif  // BUILDFLAG(ARKWEB_CARET_COLOR)

}  // namespace blink
