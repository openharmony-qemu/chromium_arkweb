// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "arkweb/chromium_ext/third_party/blink/renderer/modules/content_extraction/page_context_collection.h"

#include "arkweb/chromium_ext/third_party/blink/renderer/core/page_context_sensitive_node.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/dom_node_ids.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/dom/shadow_root.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/html/html_frame_owner_element.h"
#include "third_party/blink/renderer/core/html/html_body_element.h"
#include "third_party/blink/renderer/core/html/forms/html_input_element.h"
#include "third_party/blink/renderer/core/html_names.h"
#include "third_party/blink/renderer/core/testing/page_test_base.h"
#include "third_party/blink/renderer/core/testing/sim/sim_compositor.h"
#include "third_party/blink/renderer/core/testing/sim/sim_request.h"
#include "third_party/blink/renderer/core/testing/sim/sim_test.h"
#include "third_party/blink/renderer/modules/content_extraction/ai_page_content_agent.h"
#include "third_party/blink/renderer/modules/content_extraction/inner_text_builder.h"
#include "third_party/blink/renderer/platform/testing/runtime_enabled_features_test_helpers.h"

namespace blink {
namespace {
const mojom::blink::AIPageContentAttributes* FindNode(
    const mojom::blink::AIPageContentNode& node, int id) {
  if (node.content_attributes->dom_node_id == id) {
    return node.content_attributes.get();
  }
  for (const auto& child : node.children_nodes) {
    if (const auto* result = FindNode(*child, id)) {
      return result;
    }
  }
  return nullptr;
}

String Text(const mojom::blink::InnerTextFrame& frame) {
  String text;
  for (const auto& segment : frame.segments) {
    if (segment->is_text()) {
      text = text + segment->get_text();
    }
    if (segment->is_frame()) {
      text = text + Text(*segment->get_frame());
    }
  }
  return text;
}

class PageContextCollectionTest : public PageTestBase {
 protected:
  mojom::blink::PageContextRequestPtr Request() {
    auto request = mojom::blink::PageContextRequest::New();
    request->frames.push_back(mojom::blink::PageContextFrameIdentity::New(
        GetFrame().GetLocalFrameToken(), GetDocument().Token()));
    return request;
  }
  mojom::blink::AIPageContentPtr Apc(mojom::blink::PageContextRequestPtr request) {
    auto options = mojom::blink::AIPageContentOptions::New();
    options->mode = mojom::blink::AIPageContentMode::kActionableElements;
    options->page_context = std::move(request);
    return AIPageContentAgent::GetOrCreateForTesting(GetDocument())
        ->GetAIPageContentInternal(*options);
  }
  int Id(const char* id) {
    return DOMNodeIds::IdForNode(GetDocument().getElementById(AtomicString(id)));
  }
};

TEST_F(PageContextCollectionTest, NativeControlsAriaAndFieldProtection) {
  SetBodyInnerHTML(R"HTML(
    <label for='plain'>Account</label><input id='plain' value='ordinary'>
    <button id='disabled' disabled style='position:absolute;top:9000px'>Send</button>
    <div id='aria' role='note' aria-label='A note'></div>
    <input id='secret' type='password' value='do-not-export'>
    <input id='card' autocomplete='section-checkout cc-number' value='4111111111111111'>
  )HTML");
  const int plain = Id("plain");
  const int disabled = Id("disabled");
  const int aria = Id("aria");
  const int secret = Id("secret");
  const int card = Id("card");
  auto result = Apc(Request());
  ASSERT_TRUE(result);
  ASSERT_TRUE(FindNode(*result->root_node, plain));
  EXPECT_FALSE(FindNode(*result->root_node, plain)->page_context_sensitive);
  EXPECT_EQ(FindNode(*result->root_node, plain)->form_control_data->field_value,
            "ordinary");
  ASSERT_TRUE(FindNode(*result->root_node, disabled));
  EXPECT_TRUE(
      FindNode(*result->root_node, disabled)->node_interaction_info->is_disabled);
  ASSERT_TRUE(FindNode(*result->root_node, aria));
  EXPECT_EQ(FindNode(*result->root_node, aria)->label, "A note");
  for (int id : {secret, card}) {
    ASSERT_TRUE(FindNode(*result->root_node, id));
    EXPECT_TRUE(FindNode(*result->root_node, id)->page_context_sensitive);
    EXPECT_EQ(FindNode(*result->root_node, id)->form_control_data->field_value,
              "****");
  }
}

TEST_F(PageContextCollectionTest,
       NativeFrameAndPickerTitlesRespectAriaAndMasking) {
  ScopedInputMultipleFieldsUIForTest multiple_fields(true);
  SetBodyInnerHTML(R"HTML(
    <iframe id='frame' title='Preview frame'></iframe>
    <iframe id='aria-frame' title='Tooltip' aria-label='Frame name'></iframe>
    <button id='button' title='Tooltip'>Send</button>
    <input id='date' type='date' value='2026-11-04'>
  )HTML");
  auto* date = GetElementById("date");
  ASSERT_TRUE(date->UserAgentShadowRoot());
  auto* picker =
      date->UserAgentShadowRoot()->getElementById(AtomicString("picker"));
  ASSERT_TRUE(picker);
  ASSERT_TRUE(picker->IsPickerIndicatorElement());
  const String picker_title = picker->FastGetAttribute(html_names::kTitleAttr);
  ASSERT_FALSE(picker_title.empty());
  const int picker_id = DOMNodeIds::IdForNode(picker);
  auto result = Apc(Request());
  ASSERT_TRUE(result);
  const auto* frame = FindNode(*result->root_node, Id("frame"));
  const auto* aria_frame = FindNode(*result->root_node, Id("aria-frame"));
  const auto* button = FindNode(*result->root_node, Id("button"));
  const auto* indicator = FindNode(*result->root_node, picker_id);
  ASSERT_TRUE(frame);
  ASSERT_TRUE(aria_frame);
  ASSERT_TRUE(button);
  ASSERT_TRUE(indicator);
  EXPECT_EQ(frame->label, "Preview frame");
  EXPECT_EQ(aria_frame->label, "Frame name");
  EXPECT_TRUE(button->label.empty());
  EXPECT_EQ(indicator->label, picker_title);

  picker->setAttribute(html_names::kAriaLabelAttr, AtomicString("Choose date"));
  result = Apc(Request());
  ASSERT_TRUE(result);
  ASSERT_TRUE(FindNode(*result->root_node, picker_id));
  EXPECT_EQ(FindNode(*result->root_node, picker_id)->label, "Choose date");
  date->setAttribute(html_names::kAutocompleteAttr, AtomicString("cc-number"));
  result = Apc(Request());
  ASSERT_TRUE(result);
  ASSERT_TRUE(FindNode(*result->root_node, picker_id));
  EXPECT_EQ(FindNode(*result->root_node, picker_id)->label, "****");
}

TEST_F(PageContextCollectionTest, NativeOptionRolesPreserveExplicitAria) {
  SetBodyInnerHTML(R"HTML(
    <select size='6'>
      <option id='option'>First</option>
      <option id='aria-option' role='menuitem'
              aria-disabled='true'>Second</option>
      <option id='disabled-option' disabled>Third</option>
      <optgroup label='Group' disabled>
        <option id='group-option'>Fourth</option>
      </optgroup>
    </select>
  )HTML");
  auto result = Apc(Request());
  ASSERT_TRUE(result);
  const auto* option = FindNode(*result->root_node, Id("option"));
  const auto* aria_option = FindNode(*result->root_node, Id("aria-option"));
  ASSERT_TRUE(option);
  ASSERT_TRUE(aria_option);
  EXPECT_EQ(option->aria_role, ax::mojom::blink::Role::kListBoxOption);
  EXPECT_EQ(aria_option->aria_role, ax::mojom::blink::Role::kMenuItem);
  EXPECT_FALSE(option->node_interaction_info &&
               option->node_interaction_info->is_disabled);
  for (const char* id : {"disabled-option", "group-option", "aria-option"}) {
    const auto* disabled = FindNode(*result->root_node, Id(id));
    ASSERT_TRUE(disabled);
    ASSERT_TRUE(disabled->node_interaction_info);
    EXPECT_TRUE(disabled->node_interaction_info->is_disabled) << id;
  }
}

TEST_F(PageContextCollectionTest, SensitiveGeometryUsesNativeTransformAndClip) {
  SetBodyInnerHTML(R"HTML(
    <style>body { margin: 0 }</style>
    <div style="position:absolute;left:40px;top:30px;width:100px;height:40px;
                overflow:hidden;transform:translate(10px,20px)">
      <input id="secret" type="password" style="position:absolute;left:80px;
             top:10px;width:40px;height:20px;padding:0;border:0">
    </div>
  )HTML");
  auto result = Apc(Request());
  ASSERT_TRUE(result);
  const auto* secret = FindNode(*result->root_node, Id("secret"));
  ASSERT_TRUE(secret);
  EXPECT_TRUE(secret->page_context_sensitive);
  ASSERT_TRUE(secret->geometry);
  EXPECT_EQ(secret->geometry->visible_bounding_box, gfx::Rect(130, 60, 20, 20));
}

TEST_F(PageContextCollectionTest, SensitiveOverflowKeepsMaskedTextGeometry) {
  SetBodyInnerHTML(R"HTML(
    <style>body { margin: 0 } div { font: 16px monospace; line-height: 20px }</style>
    <div id="secret" contenteditable="true" autocomplete="cc-number"
         style="position:absolute;left:10px;top:10px;width:40px;
                white-space:pre;overflow:visible">4111111111111111</div>
    <div id="ordinary" style="position:absolute;left:300px;top:10px">Ordinary</div>
  )HTML");
  const int secret_text =
      DOMNodeIds::IdForNode(GetElementById("secret")->firstChild());
  const int ordinary_text =
      DOMNodeIds::IdForNode(GetElementById("ordinary")->firstChild());
  auto result = Apc(Request());
  ASSERT_TRUE(result);
  const auto* editor = FindNode(*result->root_node, Id("secret"));
  const auto* text = FindNode(*result->root_node, secret_text);
  const auto* ordinary = FindNode(*result->root_node, ordinary_text);
  ASSERT_TRUE(editor);
  ASSERT_TRUE(text);
  ASSERT_TRUE(ordinary);
  EXPECT_EQ(editor->page_context_value, "****");
  EXPECT_TRUE(text->page_context_sensitive);
  ASSERT_TRUE(text->text_info);
  EXPECT_EQ(text->text_info->text_content, "****");
  ASSERT_TRUE(editor->geometry);
  ASSERT_TRUE(text->geometry);
  EXPECT_EQ(editor->geometry->visible_bounding_box.width(), 40);
  EXPECT_GT(text->geometry->visible_bounding_box.right(),
            editor->geometry->visible_bounding_box.right());
  EXPECT_FALSE(ordinary->page_context_sensitive);
  ASSERT_TRUE(ordinary->text_info);
  EXPECT_EQ(ordinary->text_info->text_content, "Ordinary");
  ASSERT_TRUE(ordinary->geometry);
  EXPECT_FALSE(text->geometry->visible_bounding_box.Intersects(
      ordinary->geometry->visible_bounding_box));
}

class PageContextEmbeddedFrameTest : public SimTest {};

TEST_F(PageContextEmbeddedFrameTest,
       NestedEmbedAndObjectPreserveSensitiveGeometryAndOrdinaryApc) {
  SimRequest main("https://example.com/", "text/html");
  SimRequest viewer("https://example.com/viewer", "text/html");
  SimRequest content("https://example.com/content", "text/html");
  LoadURL("https://example.com/");
  main.Complete(R"HTML(
    <body style='margin:0'><button id='ordinary'>Normal</button>
    <embed id='viewer' type='text/html' src='/viewer'
           style='position:absolute;left:40px;top:30px;width:200px;height:120px'>
  )HTML");
  Compositor().BeginFrame();
  viewer.Complete(R"HTML(
    <body style='margin:0'>
    <object id='content' type='text/html' data='/content'
            style='position:absolute;left:20px;top:10px;width:150px;height:90px'>
    </object>
  )HTML");
  Compositor().BeginFrame();
  content.Complete(R"HTML(
    <body style='margin:0'>
    <input id='secret' type='password' value='private-value'
           style='position:absolute;left:5px;top:5px;width:40px;height:20px;
                  padding:0;border:0'>
    <input id='plain' value='ordinary-value'
           style='position:absolute;left:5px;top:45px;width:80px;height:20px'>
  )HTML");
  Compositor().BeginFrame();

  auto* owner = To<HTMLFrameOwnerElement>(
      GetDocument().getElementById(AtomicString("viewer")));
  ASSERT_TRUE(owner->contentDocument());
  Document& viewer_document = *owner->contentDocument();
  auto* inner = To<HTMLFrameOwnerElement>(
      viewer_document.getElementById(AtomicString("content")));
  ASSERT_TRUE(inner->contentDocument());
  Document& content_document = *inner->contentDocument();
  const int secret_id = DOMNodeIds::IdForNode(
      content_document.getElementById(AtomicString("secret")));
  const int plain_id = DOMNodeIds::IdForNode(
      content_document.getElementById(AtomicString("plain")));
  const int owner_id = DOMNodeIds::IdForNode(owner);
  auto options = mojom::blink::AIPageContentOptions::New();
  options->mode = mojom::blink::AIPageContentMode::kActionableElements;
  options->page_context = mojom::blink::PageContextRequest::New();
  for (Document* document :
       {&GetDocument(), &viewer_document, &content_document}) {
    options->page_context->frames.push_back(
        mojom::blink::PageContextFrameIdentity::New(
            document->GetFrame()->GetLocalFrameToken(), document->Token()));
  }
  auto* agent = AIPageContentAgent::GetOrCreateForTesting(GetDocument());
  auto result = agent->GetAIPageContentInternal(*options);
  ASSERT_TRUE(result);
  const auto* secret = FindNode(*result->root_node, secret_id);
  ASSERT_TRUE(secret);
  EXPECT_TRUE(secret->page_context_sensitive);
  EXPECT_EQ(secret->form_control_data->field_value, "****");
  ASSERT_TRUE(secret->geometry);
  EXPECT_EQ(secret->geometry->visible_bounding_box, gfx::Rect(65, 45, 40, 20));
  const auto* plain = FindNode(*result->root_node, plain_id);
  ASSERT_TRUE(plain);
  EXPECT_FALSE(plain->page_context_sensitive);
  EXPECT_EQ(plain->form_control_data->field_value, "ordinary-value");

  // Missing child document identities must still stop traversal.
  options->page_context->frames.resize(1);
  auto restricted = agent->GetAIPageContentInternal(*options);
  ASSERT_TRUE(restricted);
  EXPECT_FALSE(FindNode(*restricted->root_node, secret_id));

  // Ordinary APC keeps its existing behavior of skipping embed/object trees.
  options->page_context = nullptr;
  auto ordinary = agent->GetAIPageContentInternal(*options);
  ASSERT_TRUE(ordinary);
  EXPECT_FALSE(FindNode(*ordinary->root_node, owner_id));
  EXPECT_TRUE(FindNode(*ordinary->root_node, DOMNodeIds::IdForNode(
      GetDocument().getElementById(AtomicString("ordinary")))));
}

TEST_F(PageContextCollectionTest, SvgAndKeyboardOnlyInteractionUseNativeTree) {
  SetBodyInnerHTML(R"HTML(
    <svg width='100' height='100'><g id='svg' role='button' tabindex='0' aria-label='SVG action'>
      <rect width='90' height='90'/></g></svg>
    <div id='keyboard' tabindex='0' style='pointer-events:none'>Keyboard action</div>
  )HTML");
  const int svg = Id("svg");
  const int keyboard = Id("keyboard");
  auto result = Apc(Request());
  ASSERT_TRUE(result);
  ASSERT_TRUE(FindNode(*result->root_node, svg));
  EXPECT_EQ(FindNode(*result->root_node, svg)->label, "SVG action");
  ASSERT_TRUE(FindNode(*result->root_node, keyboard));
  ASSERT_TRUE(FindNode(*result->root_node, keyboard)->node_interaction_info);
  EXPECT_TRUE(
      FindNode(*result->root_node, keyboard)->node_interaction_info->is_focusable);
}

TEST_F(PageContextCollectionTest, CustomAriaAndEditableValues) {
  SetBodyInnerHTML(R"HTML(
    <div id='slider' role='slider' tabindex='0' aria-valuenow='42'></div>
    <div id='editable' contenteditable='true'>User text</div>
  )HTML");
  const int slider = Id("slider");
  const int editable = Id("editable");
  auto result = Apc(Request());
  ASSERT_TRUE(result);
  ASSERT_TRUE(FindNode(*result->root_node, slider));
  EXPECT_EQ(FindNode(*result->root_node, slider)->page_context_value, "42");
  EXPECT_FALSE(FindNode(*result->root_node, slider)->form_control_data);
  ASSERT_TRUE(FindNode(*result->root_node, editable));
  EXPECT_EQ(FindNode(*result->root_node, editable)->page_context_value,
            "User text");
  EXPECT_FALSE(FindNode(*result->root_node, editable)->form_control_data);
}

TEST_F(PageContextCollectionTest, SemanticValuesPreserveNativePayloads) {
  SetBodyInnerHTML(R"HTML(
    <a id='link' href='https://example.test/next' aria-valuetext='Next step'>Next</a>
    <svg id='svg' width='100' height='40' aria-valuenow='42'><text y='20'>Chart</text></svg>
    <canvas id='canvas' width='100' height='40' aria-valuetext='Drawing'></canvas>
    <div id='secret' contenteditable='true' autocomplete='cc-number'>private-value</div>
  )HTML");
  const int link = Id("link");
  const int svg = Id("svg");
  const int canvas = Id("canvas");
  const int secret = Id("secret");
  auto result = Apc(Request());
  ASSERT_TRUE(result);
  const auto* anchor = FindNode(*result->root_node, link);
  ASSERT_TRUE(anchor);
  EXPECT_EQ(anchor->attribute_type,
            mojom::blink::AIPageContentAttributeType::kAnchor);
  ASSERT_TRUE(anchor->anchor_data);
  EXPECT_EQ(anchor->anchor_data->url.GetString(), "https://example.test/next");
  EXPECT_EQ(anchor->page_context_value, "Next step");
  EXPECT_FALSE(anchor->form_control_data);
  const auto* image = FindNode(*result->root_node, svg);
  ASSERT_TRUE(image);
  EXPECT_EQ(image->attribute_type,
            mojom::blink::AIPageContentAttributeType::kSVG);
  ASSERT_TRUE(image->svg_data);
  EXPECT_EQ(image->svg_data->inner_text, "Chart");
  EXPECT_EQ(image->page_context_value, "42");
  const auto* drawing = FindNode(*result->root_node, canvas);
  ASSERT_TRUE(drawing);
  EXPECT_EQ(drawing->attribute_type,
            mojom::blink::AIPageContentAttributeType::kCanvas);
  ASSERT_TRUE(drawing->canvas_data);
  EXPECT_EQ(drawing->canvas_data->layout_size, gfx::Size(100, 40));
  EXPECT_EQ(drawing->page_context_value, "Drawing");
  const auto* protected_value = FindNode(*result->root_node, secret);
  ASSERT_TRUE(protected_value);
  EXPECT_EQ(protected_value->page_context_value, "****");
  EXPECT_FALSE(protected_value->form_control_data);
}

TEST_F(PageContextCollectionTest, SensitivePopupProtectsTextAndControlsOnly) {
  SetBodyInnerHTML(R"HTML(
    <input id="owner" autocomplete="cc-exp">
    <div id="option" role="option" aria-label="private-label">private-expiry</div>
    <input id="editor" value="private-expiry">
  )HTML");
  const int option_text = DOMNodeIds::IdForNode(
      GetElementById("option")->firstChild());
  auto ordinary = Apc(Request());
  ASSERT_TRUE(ordinary);
  const auto* ordinary_text = FindNode(*ordinary->root_node, option_text);
  ASSERT_TRUE(ordinary_text);
  EXPECT_FALSE(ordinary_text->page_context_sensitive);
  EXPECT_EQ(ordinary_text->text_info->text_content, "private-expiry");

  GetFrame().SetPagePopupOwner(*GetElementById("owner"));
  auto result = Apc(Request());
  ASSERT_TRUE(result);
  const auto* text = FindNode(*result->root_node, option_text);
  ASSERT_TRUE(text);
  EXPECT_TRUE(text->page_context_sensitive);
  EXPECT_EQ(text->text_info->text_content, "****");
  const auto* editor = FindNode(*result->root_node, Id("editor"));
  ASSERT_TRUE(editor);
  EXPECT_TRUE(editor->page_context_sensitive);
  EXPECT_EQ(editor->form_control_data->field_value, "****");
  const auto* option = FindNode(*result->root_node, Id("option"));
  ASSERT_TRUE(option);
  EXPECT_EQ(option->label, "****");
  EXPECT_FALSE(option->page_context_sensitive);
  EXPECT_FALSE(result->root_node->content_attributes->page_context_sensitive);
}

TEST_F(PageContextCollectionTest, SensitiveAriaSourceIsMasked) {
  SetBodyInnerHTML(R"HTML(
    <textarea id='secret' autocomplete='cc-number'>private-value</textarea>
    <button id='action' aria-labelledby='secret'>Pay</button>
  )HTML");
  const int action = Id("action");
  auto result = Apc(Request());
  ASSERT_TRUE(result);
  ASSERT_TRUE(FindNode(*result->root_node, action));
  EXPECT_EQ(FindNode(*result->root_node, action)->label, "****");
}

TEST_F(PageContextCollectionTest, NativeInnerTextMasksFieldsAndKeepsBodyText) {
  SetBodyInnerHTML(R"HTML(
    <p>Ordinary 4111111111111111</p>
    <textarea autocomplete='cc-number'>4111111111111111</textarea>
    <select autocomplete='cc-exp'><option>private-expiry</option></select>
    <input id='secret' type='password' value='hidden-value'>
  )HTML");
  auto* input = To<HTMLInputElement>(
      GetDocument().getElementById(AtomicString("secret")));
  input->setAttribute(html_names::kTypeAttr, AtomicString("text"));
  auto params = mojom::blink::InnerTextParams::New();
  params->page_context = Request();
  String text = Text(*InnerTextBuilder::Build(GetFrame(), *params));
  EXPECT_TRUE(text.Contains("Ordinary 4111111111111111"));
  EXPECT_FALSE(text.Contains("private-expiry"));
  EXPECT_FALSE(text.Contains("hidden-value"));
  EXPECT_TRUE(text.Contains("****"));
}

TEST_F(PageContextCollectionTest,
       BrowserAutofillClassificationAndDocumentIdentity) {
  SetBodyInnerHTML("<input id='card' value='private-value'>");
  const int card = Id("card");
  auto request = Request();
  request->payment_fields.push_back(mojom::blink::PageContextPaymentFields::New(
      GetFrame().GetLocalFrameToken(), Vector<int32_t>{card}));
  auto result = Apc(std::move(request));
  ASSERT_TRUE(result);
  EXPECT_EQ(FindNode(*result->root_node, card)->form_control_data->field_value,
            "****");
  auto* input =
      To<HTMLInputElement>(GetDocument().getElementById(AtomicString("card")));
  input->SetValue("current-value");
  request = Request();
  request->payment_fields.push_back(mojom::blink::PageContextPaymentFields::New(
      GetFrame().GetLocalFrameToken(), Vector<int32_t>()));
  result = Apc(std::move(request));
  ASSERT_TRUE(result);
  EXPECT_EQ(FindNode(*result->root_node, card)->form_control_data->field_value,
            "current-value");
  request = Request();
  request->payment_fields.push_back(mojom::blink::PageContextPaymentFields::New(
      GetFrame().GetLocalFrameToken(), Vector<int32_t>{card}));
  result = Apc(std::move(request));
  ASSERT_TRUE(result);
  EXPECT_EQ(FindNode(*result->root_node, card)->form_control_data->field_value,
            "****");
  result = Apc(Request());
  ASSERT_TRUE(result);
  EXPECT_EQ(FindNode(*result->root_node, card)->form_control_data->field_value,
            "current-value");
  request = Request();
  request->frames.clear();
  EXPECT_FALSE(Apc(std::move(request)));
  request = Request();
  request->frames[0]->document = DocumentToken();
  EXPECT_FALSE(Apc(std::move(request)));
}
}  // namespace
}  // namespace blink
