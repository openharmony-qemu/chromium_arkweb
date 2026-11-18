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

#include "third_party/blink/renderer/core/dom/events/event_target.h"
#include "third_party/googletest/src/googletest/include/gtest/gtest.h"

namespace blink {

namespace {
  constexpr char BASE64_RED_IMAGE_DATA_3_3[] =
    "iVBORw0KGgoAAAANSUhEUgAAAAMAAAADCAIAAADZSiLoAAAAEUlEQVR4n"
    "GP8zwAFTDAGEgsAHVsBBeg3qMUAAAAASUVORK5CYII=";
  constexpr int SCALE_VAL_A = 1;
  constexpr int SCALE_VAL_B = 2;
  constexpr int POINT_VAL_A = 5;
  constexpr int POINT_VAL_B = 10;
}

TEST_F(DragControllerTest, DragLinkWithRestoreDragLinkEffects) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  const int page_scale_factor = 2;
  GetFrame().GetPage()->SetPageScaleFactor(page_scale_factor);
  GetFrame().Selection().SelectAll();

  WebMouseEvent mouse_event(WebInputEvent::Type::kMouseDown,
                            WebInputEvent::kNoModifiers,
                            WebInputEvent::GetStaticTimeStampForTests());
  mouse_event.button = WebMouseEvent::Button::kRight;
  mouse_event.SetFrameScale(1);
  mouse_event.SetPositionInWidget(5, 10);
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_type_ = kDragSourceActionLink;
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  drag_state.drag_data_transfer_ = DataTransfer::Create(
      DataTransfer::kDragAndDrop, DataTransferAccessPolicy::kWritable,
      DataObject::Create());
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());
  EXPECT_TRUE(GetFrame().GetPage()->GetDragController().StartDrag(
      &GetFrame(), drag_state, mouse_event, gfx::Point(5, 10)));
  EXPECT_TRUE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsInImageDraging());
  GetFrame().GetPage()->GetDragController().DragEnded();
}

TEST_F(DragControllerTest, DragLinkWithRestoreDragLinkEffectsCustomStyle) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com' style='color: gray;'>foobarbaz</a>
  )HTML");
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_type_ = kDragSourceActionLink;
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  drag_state.drag_data_transfer_ = DataTransfer::Create(
      DataTransfer::kDragAndDrop, DataTransferAccessPolicy::kWritable,
      DataObject::Create());
  GetFrame().GetPage()->GetDragController().DragEnded();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());

  GetFrame().Selection().SelectAll();

  SetBodyInnerHTML(R"HTML(
    <a id='drag' href='https://foobarbaz.com' style='color: gray'>foobarbaz</a>
  )HTML");
  EXPECT_NE(GetDocument().getElementById(AtomicString("drag")), nullptr);
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  GetFrame().GetPage()->GetDragController().DragEnded();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());

  SetBodyInnerHTML(R"HTML(
    <a id='drag' href='https://foobarbaz.com' style='color: gray'>foobarbaz</a>
  )HTML");
  EXPECT_NE(GetDocument().getElementById(AtomicString("drag")), nullptr);
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  GetFrame().GetPage()->GetDragController().DragEnded();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());
}

TEST_F(DragControllerTest, DragImageForIsInImageDraging) {
  SetBodyInnerHTML(R"HTML(
    <img id='drag' src="data:image/png;base64,)HTML" +
                     String(BASE64_RED_IMAGE_DATA_3_3) +
                     R"HTML(" width="100%" height="auto">
  )HTML");
  WebMouseEvent mouse_event(WebInputEvent::Type::kMouseDown,
                            WebInputEvent::kNoModifiers,
                            WebInputEvent::GetStaticTimeStampForTests());
  mouse_event.button = WebMouseEvent::Button::kRight;
  mouse_event.SetFrameScale(1);
  mouse_event.SetPositionInWidget(5, 10);
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_type_ = kDragSourceActionImage;
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  drag_state.drag_data_transfer_ = DataTransfer::Create(
      DataTransfer::kDragAndDrop, DataTransferAccessPolicy::kWritable,
      DataObject::Create());
  GetFrame().GetPage()->GetDragController().StartDrag(
      &GetFrame(), drag_state, mouse_event, gfx::Point(5, 10));
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsInImageDraging());
  GetFrame().GetPage()->GetDragController().DragEnded();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsInImageDraging());
  drag_state.drag_type_ = kDragSourceActionLink;
  GetFrame().GetPage()->GetDragController().StartDragTextEffects();
}

TEST_F(DragControllerTest, FindAndRemoveGrayStyle) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
        ;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  Element* element = GetDocument().documentElement();
  ASSERT_NE(element, nullptr);

  element->setAttribute(html_names::kStyleAttr, AtomicString("; color: gray;"));
  GetFrame().GetPage()->GetDragController().FindAndRemoveGrayStyle(element);

  element->setAttribute(html_names::kStyleAttr, AtomicString("; color: gray; display: block;"));
  GetFrame().GetPage()->GetDragController().FindAndRemoveGrayStyle(element);

  element->setAttribute(html_names::kStyleAttr, AtomicString("color: gray;"));
  GetFrame().GetPage()->GetDragController().FindAndRemoveGrayStyle(element);

  element->setAttribute(html_names::kStyleAttr, AtomicString("color: gray"));
  GetFrame().GetPage()->GetDragController().FindAndRemoveGrayStyle(element);

  element->setAttribute(html_names::kStyleAttr, AtomicString("display: block;"));
  GetFrame().GetPage()->GetDragController().FindAndRemoveGrayStyle(element);
}

TEST_F(DragControllerTest, DragStateNull) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  const int page_scale_factor = 2;
  GetFrame().GetPage()->SetPageScaleFactor(page_scale_factor);
  GetFrame().Selection().SelectAll();

  // set drag_state to null
  GetFrame().GetPage()->GetDragController().ContextDestroyed();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());
  GetFrame().GetPage()->GetDragController().StartDragTextEffects();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsInTextDraging());
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsInImageDraging());
  GetFrame().GetPage()->GetDragController().StartDragImageEffects();
  GetFrame().GetPage()->GetDragController().UpdateLinkStyle(nullptr);
  GetFrame().GetPage()->GetDragController().RestoreLinkStyle(nullptr);
  GetFrame().GetPage()->GetDragController().InvalidateSelectionForDrag(nullptr);
  GetFrame().GetPage()->GetDragController().GetVisibleRectToUIInRootFrame(nullptr);

  // make drag_state
  WebMouseEvent mouse_event(WebInputEvent::Type::kMouseDown,
                            WebInputEvent::kNoModifiers,
                            WebInputEvent::GetStaticTimeStampForTests());
  mouse_event.button = WebMouseEvent::Button::kRight;
  mouse_event.SetFrameScale(1);
  mouse_event.SetPositionInWidget(5, 10);
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_type_ = kDragSourceActionLink;
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  drag_state.drag_data_transfer_ = DataTransfer::Create(
      DataTransfer::kDragAndDrop, DataTransferAccessPolicy::kWritable,
      DataObject::Create());
  EXPECT_TRUE(GetFrame().GetPage()->GetDragController().StartDrag(
      &GetFrame(), drag_state, mouse_event, gfx::Point(5, 10)));
  drag_state.drag_type_ = kDragSourceActionSelection;
  EXPECT_TRUE(GetFrame().GetPage()->GetDragController().IsInTextDraging());
  drag_state.drag_type_ = kDragSourceActionImage;
  EXPECT_TRUE(GetFrame().GetPage()->GetDragController().IsInImageDraging());
  drag_state.drag_src_ = nullptr;
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().DragLinkCheckSrcAndType());
  GetFrame().GetPage()->GetDragController().DragEnded();
  drag_state.drag_type_ = kDragSourceActionSelection;
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsInTextDraging());
}

TEST_F(DragControllerTest, StartDragTextEffects001) {
  SetBodyInnerHTML(R"HTML(
    <img id='drag' src="data:image/png;base64,)HTML" +
                     String(BASE64_RED_IMAGE_DATA_3_3) +
                     R"HTML(" width="100%" height="auto">
  )HTML");
  WebMouseEvent mouse_event(WebInputEvent::Type::kMouseDown,
                            WebInputEvent::kNoModifiers,
                            WebInputEvent::GetStaticTimeStampForTests());
  mouse_event.button = WebMouseEvent::Button::kRight;
  mouse_event.SetFrameScale(1);
  mouse_event.SetPositionInWidget(5, 10);
  ASSERT_TRUE(GetFrame().GetPage());
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_type_ = kDragSourceActionImage;
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  drag_state.drag_data_transfer_ = DataTransfer::Create(
      DataTransfer::kDragAndDrop, DataTransferAccessPolicy::kWritable,
      DataObject::Create());
  GetFrame().GetPage()->GetDragController().StartDrag(
      &GetFrame(), drag_state, mouse_event, gfx::Point(5, 10));
  GetFrame().GetPage()->GetDragController().StartDragTextEffects();
  GetFrame().GetPage()->GetDragController().DragEnded();

  drag_state.drag_src_ = nullptr;
  GetFrame().GetPage()->GetDragController().StartDragTextEffects();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsInTextDraging());
}

TEST_F(DragControllerTest, RestoreDragTextEffects001) {
  SetBodyInnerHTML(R"HTML(
    <img id='drag' src="data:image/png;base64,)HTML" +
                     String(BASE64_RED_IMAGE_DATA_3_3) +
                     R"HTML(" width="100%" height="auto">
  )HTML");
  WebMouseEvent mouse_event(WebInputEvent::Type::kMouseDown,
                            WebInputEvent::kNoModifiers,
                            WebInputEvent::GetStaticTimeStampForTests());
  mouse_event.button = WebMouseEvent::Button::kRight;
  mouse_event.SetFrameScale(1);
  mouse_event.SetPositionInWidget(5, 10);
  ASSERT_TRUE(GetFrame().GetPage());
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_type_ = kDragSourceActionImage;
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  drag_state.drag_data_transfer_ = DataTransfer::Create(
      DataTransfer::kDragAndDrop, DataTransferAccessPolicy::kWritable,
      DataObject::Create());
  GetFrame().GetPage()->GetDragController().StartDrag(
      &GetFrame(), drag_state, mouse_event, gfx::Point(5, 10));
  GetFrame().GetPage()->GetDragController().DragEnded();
  drag_state.drag_type_ = kDragSourceActionLink;
  GetFrame().GetPage()->GetDragController().RestoreDragTextEffects();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsInTextDraging());
}

TEST_F(DragControllerTest, StartDragImageEffects001) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  const int page_scale_factor = SCALE_VAL_B;
  ASSERT_TRUE(GetFrame().GetPage());
  GetFrame().GetPage()->SetPageScaleFactor(page_scale_factor);
  GetFrame().Selection().SelectAll();

  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_src_ = nullptr;
  GetFrame().GetPage()->GetDragController().StartDragImageEffects();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsInImageDraging());
}

TEST_F(DragControllerTest, RestoreDragImageEffects001) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  const int page_scale_factor = SCALE_VAL_B;
  ASSERT_TRUE(GetFrame().GetPage());
  GetFrame().GetPage()->SetPageScaleFactor(page_scale_factor);
  GetFrame().Selection().SelectAll();

  GetFrame().GetPage()->GetDragController().ContextDestroyed();
  GetFrame().GetPage()->GetDragController().StartDragTextEffects();
  GetFrame().GetPage()->GetDragController().RestoreDragImageEffects();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsInImageDraging());
}

TEST_F(DragControllerTest, StartDragLinkEffects001) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  const int page_scale_factor = SCALE_VAL_B;
  ASSERT_TRUE(GetFrame().GetPage());
  GetFrame().GetPage()->SetPageScaleFactor(page_scale_factor);
  GetFrame().Selection().SelectAll();

  WebMouseEvent mouse_event(WebInputEvent::Type::kMouseDown,
                            WebInputEvent::kNoModifiers,
                            WebInputEvent::GetStaticTimeStampForTests());
  mouse_event.button = WebMouseEvent::Button::kRight;
  mouse_event.SetFrameScale(SCALE_VAL_A);
  mouse_event.SetPositionInWidget(POINT_VAL_A, POINT_VAL_B);

  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_type_ = kDragSourceActionLink;
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  drag_state.drag_data_transfer_ = DataTransfer::Create(
      DataTransfer::kDragAndDrop, DataTransferAccessPolicy::kWritable,
      DataObject::Create());

  EXPECT_TRUE(GetFrame().GetPage()->GetDragController().StartDrag(
      &GetFrame(), drag_state, mouse_event, gfx::Point(POINT_VAL_A, POINT_VAL_B)));

  Node* node = drag_state.drag_src_.Get();
  ASSERT_TRUE(node);
  node->SetLayoutObject(nullptr);
  GetFrame().GetPage()->GetDragController().StartDragLinkEffects();
  GetFrame().GetPage()->GetDragController().RestoreDragLinkEffects();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());
}

TEST_F(DragControllerTest, DragLinkCheckSrcAndType) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  const int page_scale_factor = 2;
  ASSERT_TRUE(GetFrame().GetPage());
  GetFrame().GetPage()->SetPageScaleFactor(page_scale_factor);
  GetFrame().Selection().SelectAll();

  // set drag_state to null
  GetFrame().GetPage()->GetDragController().ContextDestroyed();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());
  GetFrame().GetPage()->GetDragController().StartDragTextEffects();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsInTextDraging());
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsInImageDraging());

  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_type_ = kDragSourceActionLink;
  drag_state.drag_src_ = nullptr;

  GetFrame().GetPage()->GetDragController().SetDragInitState(true);
  GetFrame().GetPage()->GetDragController().StartDragTextEffects();
  GetFrame().GetPage()->GetDragController().StartDragImageEffects();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().DragLinkCheckSrcAndType());
}

TEST_F(DragControllerTest, IsDragEnabledTest) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_src_ = nullptr;
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsDragEnabled());
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  GetFrame().GetPage()->GetDragController().ContextDestroyed();
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsDragEnabled());
}

TEST_F(DragControllerTest, IsDragEnabledTestWithElement) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  EXPECT_TRUE(GetFrame().GetPage()->GetDragController().IsDragEnabled());
}

TEST_F(DragControllerTest, GetVisibleRectToUIInRootFrameTest) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      body {
        width: 100px;
        height: 100px;
      }
    </style>
    <body></body>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto result = GetFrame().GetPage()->GetDragController().GetVisibleRectToUIInRootFrame(&GetFrame());
  EXPECT_TRUE(result.width() >= 0 && result.height() >= 0);
}

TEST_F(DragControllerTest, GetVisibleRectToUIInRootFrameNullFrameTest) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      body {
        width: 100px;
        height: 100px;
      }
    </style>
    <body></body>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto result = GetFrame().GetPage()->GetDragController().GetVisibleRectToUIInRootFrame(nullptr);
  EXPECT_TRUE(result.IsEmpty());
}

TEST_F(DragControllerTest, StartDragTextEffectsWithSelection) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_type_ = kDragSourceActionSelection;
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  drag_state.drag_data_transfer_ = DataTransfer::Create(
      DataTransfer::kDragAndDrop, DataTransferAccessPolicy::kWritable,
      DataObject::Create());
  GetFrame().GetPage()->GetDragController().StartDragTextEffects();
}

TEST_F(DragControllerTest, RestoreDragTextEffectsWithSelection) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_type_ = kDragSourceActionSelection;
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  drag_state.drag_data_transfer_ = DataTransfer::Create(
      DataTransfer::kDragAndDrop, DataTransferAccessPolicy::kWritable,
      DataObject::Create());
  GetFrame().GetPage()->GetDragController().RestoreDragTextEffects();
}

TEST_F(DragControllerTest, UpdateLinkStyleWithChildNodes) {
  SetBodyInnerHTML(R"HTML(
    <div id='parent' style='color: blue;'>
      <span id='child1' style='color: red;'>child1</span>
      <span id='child2' style='color: green;'>child2</span>
    </div>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  Element* parent = GetDocument().getElementById(AtomicString("parent"));
  ASSERT_NE(parent, nullptr);
  GetFrame().GetPage()->GetDragController().UpdateLinkStyle(parent);
}

TEST_F(DragControllerTest, RestoreLinkStyleWithChildNodes) {
  SetBodyInnerHTML(R"HTML(
    <div id='parent' style='color: gray;'>
      <span id='child1' style='color: gray;'>child1</span>
      <span id='child2' style='color: gray;'>child2</span>
    </div>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  Element* parent = GetDocument().getElementById(AtomicString("parent"));
  ASSERT_NE(parent, nullptr);
  GetFrame().GetPage()->GetDragController().RestoreLinkStyle(parent);
}

TEST_F(DragControllerTest, RestoreLinkStyleWithNullChildList) {
  SetBodyInnerHTML(R"HTML(
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  Element* drag = GetDocument().getElementById(AtomicString("drag"));
  ASSERT_NE(drag, nullptr);
  GetFrame().GetPage()->GetDragController().RestoreLinkStyle(drag);
}

TEST_F(DragControllerTest, IsHyperLinkDraggingWithSelection) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  GetFrame().Selection().SelectAll();
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_type_ = kDragSourceActionLink;
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  drag_state.drag_data_transfer_ = DataTransfer::Create(
      DataTransfer::kDragAndDrop, DataTransferAccessPolicy::kWritable,
      DataObject::Create());
  WebMouseEvent mouse_event(WebInputEvent::Type::kMouseDown,
                            WebInputEvent::kNoModifiers,
                            WebInputEvent::GetStaticTimeStampForTests());
  mouse_event.button = WebMouseEvent::Button::kRight;
  mouse_event.SetFrameScale(1);
  mouse_event.SetPositionInWidget(5, 10);
  GetFrame().GetPage()->GetDragController().StartDrag(
      &GetFrame(), drag_state, mouse_event, gfx::Point(5, 10));
  EXPECT_TRUE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());
}

TEST_F(DragControllerTest, IsHyperLinkDraggingWithoutSelectionFocus) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      a {
        width: 50px;
        height: 40px;
        font-size: 30px;
        margin-top: 2px;
        display: block;
      }
    </style>
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  drag_state.drag_type_ = kDragSourceActionLink;
  drag_state.drag_src_ = GetDocument().getElementById(AtomicString("drag"));
  drag_state.drag_data_transfer_ = DataTransfer::Create(
      DataTransfer::kDragAndDrop, DataTransferAccessPolicy::kWritable,
      DataObject::Create());
  WebMouseEvent mouse_event(WebInputEvent::Type::kMouseDown,
                            WebInputEvent::kNoModifiers,
                            WebInputEvent::GetStaticTimeStampForTests());
  mouse_event.button = WebMouseEvent::Button::kRight;
  mouse_event.SetFrameScale(1);
  mouse_event.SetPositionInWidget(5, 10);
  GetFrame().GetPage()->GetDragController().StartDrag(
      &GetFrame(), drag_state, mouse_event, gfx::Point(5, 10));
  EXPECT_FALSE(GetFrame().GetPage()->GetDragController().IsHyperLinkDragging());
}

// IsDragEnabled: drag_src_ is a Text node (not an Element), so DynamicTo
// returns null and the function returns true (line 484-485).
TEST_F(DragControllerTest, IsDragEnabledTextNodeReturnsTrue) {
  SetBodyInnerHTML(R"HTML(
    <div id='parent'>text content</div>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& drag_state = GetFrame().GetPage()->GetDragController().GetDragState();
  // Set drag_src_ to a Text node (firstChild of div), not an Element.
  Node* text_node = GetDocument().getElementById(AtomicString("parent"))->firstChild();
  ASSERT_TRUE(text_node);
  ASSERT_FALSE(DynamicTo<Element>(text_node));
  drag_state.drag_src_ = text_node;
  EXPECT_TRUE(GetFrame().GetPage()->GetDragController().IsDragEnabled());
}

// UpdateLinkStyle: child node is a Text node (DynamicTo<Element> returns
// null → continue), covering the continue branch at line 147-148.
TEST_F(DragControllerTest, UpdateLinkStyleWithTextNodeChild) {
  SetBodyInnerHTML(R"HTML(
    <div id='parent' style='color: blue;'>text child<span>elem</span></div>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  Element* parent = GetDocument().getElementById(AtomicString("parent"));
  ASSERT_NE(parent, nullptr);
  // First child is a Text node, second is a span Element.
  GetFrame().GetPage()->GetDragController().UpdateLinkStyle(parent);
  // Verify the span got the gray style appended.
  Element* span = DynamicTo<Element>(parent->lastChild());
  ASSERT_TRUE(span);
  EXPECT_TRUE(span->getAttribute(html_names::kStyleAttr).Contains("color: gray"));
}

// RestoreLinkStyle: child node is a Text node (DynamicTo<Element> returns
// null → skip), covering the implicit continue at line 206-207.
TEST_F(DragControllerTest, RestoreLinkStyleWithTextNodeChild) {
  SetBodyInnerHTML(R"HTML(
    <div id='parent' style='color: gray;'>text child<span style='color: gray;'>elem</span></div>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  Element* parent = GetDocument().getElementById(AtomicString("parent"));
  ASSERT_NE(parent, nullptr);
  GetFrame().GetPage()->GetDragController().RestoreLinkStyle(parent);
  // Verify the span's gray style was removed.
  Element* span = DynamicTo<Element>(parent->lastChild());
  ASSERT_TRUE(span);
  EXPECT_FALSE(span->getAttribute(html_names::kStyleAttr).Contains("color: gray"));
}

// FindAndRemoveGrayStyle: grayStyle at the end of attribute (pos + length
// == styleAttr.length()), covering the true branch at line 224-227.
TEST_F(DragControllerTest, FindAndRemoveGrayStyleAtEnd) {
  SetBodyInnerHTML(R"HTML(
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  Element* element = GetDocument().getElementById(AtomicString("drag"));
  ASSERT_NE(element, nullptr);
  // "; color: gray;" at the end → pos + length == styleAttr.length()
  element->setAttribute(html_names::kStyleAttr, AtomicString("display: block; color: gray;"));
  GetFrame().GetPage()->GetDragController().FindAndRemoveGrayStyle(element);
  EXPECT_FALSE(element->getAttribute(html_names::kStyleAttr).Contains("color: gray"));
}

// FindAndRemoveGrayStyle: grayStyle in the middle (pos + length !=
// styleAttr.length()), covering the else branch at line 228-231.
TEST_F(DragControllerTest, FindAndRemoveGrayStyleInMiddle) {
  SetBodyInnerHTML(R"HTML(
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  Element* element = GetDocument().getElementById(AtomicString("drag"));
  ASSERT_NE(element, nullptr);
  // "; color: gray;" in the middle, not at end → replaces with ";"
  element->setAttribute(html_names::kStyleAttr, AtomicString("; color: gray; display: block;"));
  GetFrame().GetPage()->GetDragController().FindAndRemoveGrayStyle(element);
  String result = element->getAttribute(html_names::kStyleAttr);
  EXPECT_FALSE(result.Contains("color: gray"));
  EXPECT_TRUE(result.Contains("display: block"));
}

// GetVisibleRectToUIInRootFrame: valid frame with page scale and scroll
// offset, covering the full calculation path at lines 449-461.
TEST_F(DragControllerTest, GetVisibleRectToUIInRootFrameWithScaleAndScroll) {
  SetBodyInnerHTML(R"HTML(
    <style>
      * { margin: 0; }
      body { width: 200px; height: 200px; }
    </style>
    <body></body>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  const float page_scale = 2.0f;
  GetFrame().GetPage()->SetPageScaleFactor(page_scale);
  auto result = GetFrame().GetPage()->GetDragController().GetVisibleRectToUIInRootFrame(&GetFrame());
  EXPECT_GE(result.width(), 0);
  EXPECT_GE(result.height(), 0);
}

TEST_F(DragControllerTest, DragLinkCheckSrcAndTypeWithNullDragState) {
  SetBodyInnerHTML(R"HTML(
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& controller = GetFrame().GetPage()->GetDragController();
  controller.SetDragInitState(true);
  controller.ContextDestroyed();
  EXPECT_FALSE(controller.DragLinkCheckSrcAndType());
}

TEST_F(DragControllerTest, StartDragLinkEffectsWithElement) {
  SetBodyInnerHTML(R"HTML(
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& controller = GetFrame().GetPage()->GetDragController();
  Element* drag = GetDocument().getElementById(AtomicString("drag"));
  ASSERT_NE(drag, nullptr);
  auto& drag_state = controller.GetDragState();
  drag_state.drag_type_ = kDragSourceActionLink;
  drag_state.drag_src_ = drag;
  controller.SetDragInitState(true);
  controller.StartDragLinkEffects();
  EXPECT_TRUE(drag->getAttribute(html_names::kStyleAttr).Contains("color: gray"));
}

TEST_F(DragControllerTest, RestoreDragLinkEffectsWithElement) {
  SetBodyInnerHTML(R"HTML(
    <a id='drag' href='https://foobarbaz.com' style='color: gray;'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& controller = GetFrame().GetPage()->GetDragController();
  Element* drag = GetDocument().getElementById(AtomicString("drag"));
  ASSERT_NE(drag, nullptr);
  auto& drag_state = controller.GetDragState();
  drag_state.drag_type_ = kDragSourceActionLink;
  drag_state.drag_src_ = drag;
  controller.SetDragInitState(true);
  controller.RestoreDragLinkEffects();
  EXPECT_FALSE(drag->getAttribute(html_names::kStyleAttr).Contains("color: gray"));
}

TEST_F(DragControllerTest, StartDragTextEffectsWithImageElement) {
  SetBodyInnerHTML(R"HTML(
    <img id='drag' src="data:image/png;base64,)HTML" +
                     String(BASE64_RED_IMAGE_DATA_3_3) +
                     R"HTML(" width="100%" height="auto">
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& controller = GetFrame().GetPage()->GetDragController();
  Element* drag = GetDocument().getElementById(AtomicString("drag"));
  ASSERT_NE(drag, nullptr);
  auto& drag_state = controller.GetDragState();
  drag_state.drag_type_ = kDragSourceActionImage;
  drag_state.drag_src_ = drag;
  controller.SetDragInitState(true);
  EXPECT_TRUE(controller.IsInImageDraging());
  controller.StartDragTextEffects();
  EXPECT_TRUE(controller.IsInImageDraging());
}

TEST_F(DragControllerTest, RestoreDragTextEffectsWithImageElement) {
  SetBodyInnerHTML(R"HTML(
    <img id='drag' src="data:image/png;base64,)HTML" +
                     String(BASE64_RED_IMAGE_DATA_3_3) +
                     R"HTML(" width="100%" height="auto">
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& controller = GetFrame().GetPage()->GetDragController();
  Element* drag = GetDocument().getElementById(AtomicString("drag"));
  ASSERT_NE(drag, nullptr);
  auto& drag_state = controller.GetDragState();
  drag_state.drag_type_ = kDragSourceActionImage;
  drag_state.drag_src_ = drag;
  controller.SetDragInitState(true);
  controller.RestoreDragTextEffects();
  EXPECT_TRUE(controller.IsInImageDraging());
}

TEST_F(DragControllerTest, StartDragImageEffectsWithNonImageElement) {
  SetBodyInnerHTML(R"HTML(
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& controller = GetFrame().GetPage()->GetDragController();
  Element* drag = GetDocument().getElementById(AtomicString("drag"));
  ASSERT_NE(drag, nullptr);
  auto& drag_state = controller.GetDragState();
  drag_state.drag_src_ = drag;
  controller.StartDragImageEffects();
  EXPECT_FALSE(drag->getAttribute(html_names::kStyleAttr).Contains("filter"));
}

TEST_F(DragControllerTest, StartDragImageEffectsWithOpacityStyle) {
  SetBodyInnerHTML(R"HTML(
    <img id='drag' src="data:image/png;base64,)HTML" +
                     String(BASE64_RED_IMAGE_DATA_3_3) +
                     R"HTML(" style='opacity: 0.5;' width="100%" height="auto">
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& controller = GetFrame().GetPage()->GetDragController();
  Element* drag = GetDocument().getElementById(AtomicString("drag"));
  ASSERT_NE(drag, nullptr);
  auto& drag_state = controller.GetDragState();
  drag_state.drag_src_ = drag;
  controller.StartDragImageEffects();
  String style = drag->getAttribute(html_names::kStyleAttr);
  EXPECT_TRUE(style.Contains("opacity: 0.5"));
  EXPECT_FALSE(style.Contains("filter"));
}

TEST_F(DragControllerTest, RestoreDragImageEffectsWithNonImageElement) {
  SetBodyInnerHTML(R"HTML(
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& controller = GetFrame().GetPage()->GetDragController();
  Element* drag = GetDocument().getElementById(AtomicString("drag"));
  ASSERT_NE(drag, nullptr);
  auto& drag_state = controller.GetDragState();
  drag_state.drag_src_ = drag;
  controller.RestoreDragImageEffects();
  EXPECT_FALSE(drag->getAttribute(html_names::kStyleAttr).Contains("filter"));
}

TEST_F(DragControllerTest, RestoreDragImageEffectsWithStartedEffects) {
  SetBodyInnerHTML(R"HTML(
    <img id='drag' src="data:image/png;base64,)HTML" +
                     String(BASE64_RED_IMAGE_DATA_3_3) +
                     R"HTML(" width="100%" height="auto">
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& controller = GetFrame().GetPage()->GetDragController();
  Element* drag = GetDocument().getElementById(AtomicString("drag"));
  ASSERT_NE(drag, nullptr);
  auto& drag_state = controller.GetDragState();
  drag_state.drag_src_ = drag;
  controller.StartDragImageEffects();
  controller.RestoreDragImageEffects();
  EXPECT_FALSE(drag->getAttribute(html_names::kStyleAttr).Contains("filter"));
}

TEST_F(DragControllerTest, IsDragEnabledWithNullDragSrc) {
  SetBodyInnerHTML(R"HTML(
    <a id='drag' href='https://foobarbaz.com'>foobarbaz</a>
  )HTML");
  ASSERT_TRUE(GetFrame().GetPage());
  auto& controller = GetFrame().GetPage()->GetDragController();
  auto& drag_state = controller.GetDragState();
  drag_state.drag_src_ = nullptr;
  EXPECT_FALSE(controller.IsDragEnabled());
}

}