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

#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/typed_dict_converter.h"

#include "base/test/bind.h"
#include "base/test/scoped_feature_list.h"
#include "components/optimization_guide/content/browser/page_content_proto_util.h"
#include "content/public/test/test_renderer_host.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/common/features.h"
#include "third_party/blink/public/mojom/content_extraction/ai_page_content.mojom.h"
#include "third_party/blink/public/mojom/content_extraction/inner_text.mojom.h"

namespace extensions::hwext {
namespace {
namespace data = ::hwext::page_context;
namespace api = extensions::api::hwext_page_context;
namespace proto = optimization_guide::proto;

class PageTypedDictionaryTest : public content::RenderViewHostTestHarness {
 protected:
  data::CollectedPageContext Sample() {
    NavigateAndCommit(GURL("https://example.test/"));
    data::CollectedPageContext collected;
    data::ContentFrame frame;
    frame.host = main_rfh()->GetGlobalId();
    frame.frame = main_rfh()->GetFrameToken();
    frame.accessible = true;
    collected.frames.push_back(frame);
    collected.inner_text =
        std::make_unique<content_extraction::InnerTextResult>();
    collected.inner_text->inner_text = "Ordinary body 4111 1111 1111 1111";
    collected.apc.emplace();
    auto& native = *collected.apc;
    native.document_identifiers["native-document"] =
        main_rfh()->GetWeakDocumentPtr();
    native.proto.mutable_main_frame_data()->mutable_document_identifier()
        ->set_serialized_token("native-document");
    native.proto.mutable_main_frame_data()->set_title("Checkout");
    auto* root = native.proto.mutable_root_node()->mutable_content_attributes();
    root->set_attribute_type(proto::CONTENT_ATTRIBUTE_ROOT);
    root->set_common_ancestor_dom_node_id(1);
    auto metadata = blink::mojom::FrameMetadata::New();
    metadata->url = GURL("https://example.test/");
    metadata->page_context_document_identifier = "native-document";
    metadata->meta_tags.push_back(
        blink::mojom::MetaTag::New("description", "Page summary"));
    native.metadata->frame_metadata.push_back(std::move(metadata));
    return collected;
  }
};

TEST_F(PageTypedDictionaryTest, UsesNativeMetadataAndDoesNotScanOrdinaryText) {
  auto result =
      ToTypedPageContext(Sample(), 7, "doc", "https://example.test", 1234);
  ASSERT_TRUE(result.has_value());
  ASSERT_TRUE(result->inner_text);
  EXPECT_EQ(result->inner_text->text, "Ordinary body 4111 1111 1111 1111");
  EXPECT_FALSE(result->inner_text->truncated);
  ASSERT_TRUE(result->metadata);
  EXPECT_EQ(result->metadata->title, "Checkout");
  ASSERT_EQ(result->metadata->frames.size(), 1u);
  EXPECT_EQ(result->metadata->frames[0].meta_tags[0].content, "Page summary");
  EXPECT_TRUE(result->omissions.empty());
  EXPECT_FALSE(result->ToValue().contains("proto"));
}

TEST_F(PageTypedDictionaryTest, NativeApcFailureKeepsIndependentText) {
  auto collected = Sample();
  collected.apc = base::unexpected("renderer unavailable");
  auto result =
      ToTypedPageContext(std::move(collected), 7, "doc", "https://test", 0);
  ASSERT_TRUE(result.has_value());
  EXPECT_TRUE(result->inner_text);
  EXPECT_FALSE(result->annotated_page_content);
  EXPECT_FALSE(result->metadata);
  EXPECT_EQ(result->omissions.size(), 2u);
}

TEST_F(PageTypedDictionaryTest, RolesHtmlLabelAndProtectedValue) {
  auto collected = Sample();
  auto* root = collected.apc->proto.mutable_root_node();
  auto* label = root->add_children_nodes();
  label->mutable_content_attributes()->set_common_ancestor_dom_node_id(2);
  label->mutable_content_attributes()->set_label_for_dom_node_id(3);
  label->mutable_content_attributes()
      ->mutable_text_data()
      ->set_text_content("Account");
  auto* control = root->add_children_nodes()->mutable_content_attributes();
  control->set_common_ancestor_dom_node_id(3);
  control->mutable_form_control_data()
      ->set_form_control_type(proto::FORM_CONTROL_TYPE_INPUT_TEXT);
  control->mutable_form_control_data()->set_field_value("ordinary");
  auto* secret = root->add_children_nodes()->mutable_content_attributes();
  secret->set_common_ancestor_dom_node_id(4);
  secret->set_label("****");
  secret->mutable_form_control_data()->set_field_value("****");
  auto* aria = root->add_children_nodes()->mutable_content_attributes();
  aria->set_common_ancestor_dom_node_id(5);
  aria->set_aria_role(proto::AX_ROLE_SWITCH);
  aria->set_label("Power");
  for (auto role :
       {proto::AX_ROLE_LISTBOXOPTION, proto::AX_ROLE_MENULISTOPTION}) {
    auto* option = root->add_children_nodes()->mutable_content_attributes();
    option->set_aria_role(role);
  }
  auto result =
      ToTypedPageContext(std::move(collected), 7, "doc", "https://test", 0);
  ASSERT_TRUE(result.has_value());
  const auto& nodes = result->annotated_page_content->nodes;
  ASSERT_EQ(nodes.size(), 7u);
  EXPECT_EQ(nodes[2].role, "textbox");
  EXPECT_EQ(nodes[2].label, "Account");
  EXPECT_EQ(nodes[2].value, "ordinary");
  EXPECT_TRUE(nodes[3].redacted);
  EXPECT_EQ(nodes[3].value, "****");
  EXPECT_EQ(nodes[4].role, "switch");
  EXPECT_EQ(nodes[5].role, "option");
  EXPECT_EQ(nodes[6].role, "option");
}

TEST_F(PageTypedDictionaryTest, AssociatedLabelsExcludeOnlyTheirOwnControl) {
  for (auto type : {proto::FORM_CONTROL_TYPE_INPUT_TEXT,
                    proto::FORM_CONTROL_TYPE_TEXT_AREA}) {
    for (const char* native_label : {"", "Explicit", "****"}) {
      SCOPED_TRACE(native_label);
      auto collected = Sample();
      auto* root = collected.apc->proto.mutable_root_node();
      auto* label = root->add_children_nodes();
      label->mutable_content_attributes()->set_label_for_dom_node_id(3);
      label->mutable_content_attributes()
          ->mutable_text_data()
          ->set_text_content("Account ");
      auto* control = label->add_children_nodes();
      auto* attributes = control->mutable_content_attributes();
      attributes->set_common_ancestor_dom_node_id(3);
      attributes->set_label(native_label);
      attributes->mutable_form_control_data()->set_form_control_type(type);
      attributes->mutable_form_control_data()->set_field_value("ordinary");
      control->add_children_nodes()
          ->mutable_content_attributes()
          ->mutable_text_data()
          ->set_text_content("ordinary");
      // Another embedded control can contribute to the associated name.
      auto* embedded = label->add_children_nodes();
      embedded->mutable_content_attributes()->set_common_ancestor_dom_node_id(
          4);
      embedded->mutable_content_attributes()
          ->mutable_form_control_data()
          ->set_field_value("5");
      embedded->add_children_nodes()
          ->mutable_content_attributes()
          ->mutable_text_data()
          ->set_text_content("5");
      // This additional label appears after the target control.
      auto* after = root->add_children_nodes()->mutable_content_attributes();
      after->set_label_for_dom_node_id(3);
      after->mutable_text_data()->set_text_content("times");
      auto result =
          ToTypedPageContext(std::move(collected), 7, "doc", "https://test", 0);
      ASSERT_TRUE(result.has_value());
      const auto& nodes = result->annotated_page_content->nodes;
      ASSERT_EQ(nodes.size(), 7u);
      EXPECT_EQ(nodes[2].label,
                *native_label ? native_label : "Account 5 times");
      EXPECT_EQ(nodes[2].value, nodes[2].redacted ? "****" : "ordinary");
      EXPECT_EQ(nodes[2].redacted, std::string(native_label) == "****");
    }
  }
}

TEST_F(PageTypedDictionaryTest, InputButtonsUseProtectedValueAsName) {
  auto collected = Sample();
  auto* root = collected.apc->proto.mutable_root_node();
  int id = 2;
  for (auto type : {proto::FORM_CONTROL_TYPE_INPUT_BUTTON,
                    proto::FORM_CONTROL_TYPE_INPUT_SUBMIT,
                    proto::FORM_CONTROL_TYPE_INPUT_RESET,
                    proto::FORM_CONTROL_TYPE_INPUT_IMAGE}) {
    auto* attributes = root->add_children_nodes()->mutable_content_attributes();
    attributes->set_common_ancestor_dom_node_id(id++);
    attributes->mutable_form_control_data()->set_form_control_type(type);
    attributes->mutable_form_control_data()->set_field_value("Send");
  }
  auto result =
      ToTypedPageContext(std::move(collected), 7, "doc", "https://test", 0);
  ASSERT_TRUE(result.has_value());
  const auto& nodes = result->annotated_page_content->nodes;
  ASSERT_EQ(nodes.size(), 5u);
  for (size_t i = 1; i < nodes.size(); ++i) {
    EXPECT_EQ(nodes[i].role, "button");
    EXPECT_EQ(nodes[i].label, "Send");
  }
}

TEST_F(PageTypedDictionaryTest, NativeSelectValueAndCheckedState) {
  for (bool selected : {false, true}) {
    for (bool sensitive : {false, true}) {
      SCOPED_TRACE(selected);
      SCOPED_TRACE(sensitive);
      auto collected = Sample();
      auto* root = collected.apc->proto.mutable_root_node();
      auto* select = root->add_children_nodes()
                         ->mutable_content_attributes()
                         ->mutable_form_control_data();
      select->set_form_control_type(proto::FORM_CONTROL_TYPE_SELECT_MULTIPLE);
      if (sensitive) {
        select->set_field_value("****");
      }
      for (const char* value : {"first", "second"}) {
        auto* option = select->add_select_options();
        option->set_value(value);
        option->set_is_selected(selected);
      }
      for (auto type : {proto::FORM_CONTROL_TYPE_INPUT_CHECKBOX,
                        proto::FORM_CONTROL_TYPE_INPUT_RADIO}) {
        auto* control = root->add_children_nodes()
                            ->mutable_content_attributes()
                            ->mutable_form_control_data();
        control->set_form_control_type(type);
        control->set_field_value("on");
        control->set_is_checked(type ==
                                proto::FORM_CONTROL_TYPE_INPUT_CHECKBOX);
      }
      auto result =
          ToTypedPageContext(std::move(collected), 7, "doc", "https://test", 0);
      ASSERT_TRUE(result.has_value());
      const auto& nodes = result->annotated_page_content->nodes;
      ASSERT_EQ(nodes.size(), 4u);
      EXPECT_EQ(nodes[1].value, sensitive ? "****" : selected ? "first" : "");
      EXPECT_FALSE(nodes[1].checked);
      EXPECT_EQ(nodes[2].value, "on");
      EXPECT_EQ(nodes[2].checked, true);
      EXPECT_EQ(nodes[3].value, "on");
      EXPECT_EQ(nodes[3].checked, false);
    }
  }
}

TEST_F(PageTypedDictionaryTest,
       SemanticValuesPopupAndSensitiveRectsSurviveNativeProtoConversion) {
  base::test::ScopedFeatureList features;
  features.InitAndEnableFeature(blink::features::kAIPageContentIncludePopupWindows);
  auto collected = Sample();
  collected.apc->proto.Clear();
  collected.apc->metadata = blink::mojom::PageMetadata::New();
  auto page = blink::mojom::AIPageContent::New();
  page->frame_data = blink::mojom::AIPageContentFrameData::New();
  page->frame_data->frame_interaction_info =
      blink::mojom::AIPageContentFrameInteractionInfo::New();
  page->root_node = blink::mojom::AIPageContentNode::New();
  page->root_node->content_attributes =
      blink::mojom::AIPageContentAttributes::New();
  page->root_node->content_attributes->attribute_type =
      blink::mojom::AIPageContentAttributeType::kRoot;
  int id = 2;
  for (const char* value : {"Next step", "****", ""}) {
    auto child = blink::mojom::AIPageContentNode::New();
    auto attributes = blink::mojom::AIPageContentAttributes::New();
    attributes->dom_node_id = id++;
    attributes->attribute_type =
        blink::mojom::AIPageContentAttributeType::kAnchor;
    attributes->anchor_data = blink::mojom::AIPageContentAnchorData::New();
    attributes->anchor_data->url = GURL("https://example.test/next");
    attributes->page_context_value = value;
    attributes->geometry = blink::mojom::AIPageContentGeometry::New();
    attributes->geometry->visible_bounding_box = gfx::Rect(10, 20, 90, 40);
    if (attributes->dom_node_id == 3) {
      attributes->page_context_sensitive = true;
      attributes->geometry->fragment_visible_bounding_boxes = {
          gfx::Rect(10, 20, 15, 10), gfx::Rect(10, 50, 20, 10)};
    }
    child->content_attributes = std::move(attributes);
    page->root_node->children_nodes.push_back(std::move(child));
  }
  // Native Blink has already offset popup geometry into the main viewport.
  auto popup = blink::mojom::AIPageContentPopup::New();
  popup->root_node = blink::mojom::AIPageContentNode::New();
  popup->root_node->content_attributes =
      blink::mojom::AIPageContentAttributes::New();
  auto& popup_attributes = *popup->root_node->content_attributes;
  popup_attributes.attribute_type =
      blink::mojom::AIPageContentAttributeType::kRoot;
  popup_attributes.dom_node_id = id++;
  popup->opener_dom_node_id = 2;
  for (const char* value : {"November", "****"}) {
    auto child = blink::mojom::AIPageContentNode::New();
    auto attributes = blink::mojom::AIPageContentAttributes::New();
    attributes->dom_node_id = id++;
    attributes->attribute_type =
        blink::mojom::AIPageContentAttributeType::kContainer;
    attributes->aria_role = ax::mojom::Role::kSlider;
    attributes->page_context_value = value;
    child->content_attributes = std::move(attributes);
    popup->root_node->children_nodes.push_back(std::move(child));
  }
  popup_attributes.page_context_sensitive = true;
  popup_attributes.geometry = blink::mojom::AIPageContentGeometry::New();
  popup_attributes.geometry->visible_bounding_box = gfx::Rect(70, 85, 14, 10);
  page->frame_data->popup = std::move(popup);
  const content::GlobalRenderFrameHostToken frame_token{
      main_rfh()->GetGlobalId().child_id, main_rfh()->GetFrameToken()};
  optimization_guide::AIPageContentMap pages;
  pages[frame_token] = std::move(page);
  auto options = blink::mojom::AIPageContentOptions::New();
  options->page_context = blink::mojom::PageContextRequest::New();
  optimization_guide::FrameTokenSet frame_tokens;
  auto converted = optimization_guide::ConvertAIPageContentToProto(
      std::move(options), frame_token, pages,
      base::BindLambdaForTesting(
          [&](int, blink::FrameToken) ->
              std::optional<optimization_guide::RenderFrameInfo> {
            optimization_guide::RenderFrameInfo info;
            info.global_frame_token = frame_token;
            info.url = GURL("https://example.test/");
            info.source_origin = url::Origin::Create(info.url);
            info.serialized_server_token = "native-document";
            return info;
          }),
      frame_tokens, *collected.apc);
  ASSERT_TRUE(converted.has_value());
  const std::vector<gfx::RectF> expected_rects = {
      gfx::RectF(10, 20, 15, 10), gfx::RectF(10, 50, 20, 10),
      gfx::RectF(70, 85, 14, 10)};
  EXPECT_EQ(collected.apc->metadata->page_context_sensitive_rects, expected_rects);
  const auto& attributes =
      collected.apc->proto.root_node().children_nodes(0).content_attributes();
  EXPECT_EQ(attributes.attribute_type(), proto::CONTENT_ATTRIBUTE_ANCHOR);
  EXPECT_EQ(attributes.anchor_data().url(), "https://example.test/next");
  EXPECT_FALSE(attributes.has_form_control_data());
  auto result = ToTypedPageContext(std::move(collected), 7, "doc",
                                  "https://example.test", 0);
  ASSERT_TRUE(result.has_value());
  const auto& nodes = result->annotated_page_content->nodes;
  ASSERT_EQ(nodes.size(), 7u);
  EXPECT_EQ(nodes[1].role, "link");
  EXPECT_EQ(nodes[1].value, "Next step");
  EXPECT_TRUE(nodes[1].interactive);
  EXPECT_FALSE(nodes[1].redacted);
  EXPECT_EQ(nodes[2].value, "****");
  EXPECT_TRUE(nodes[2].redacted);
  ASSERT_TRUE(nodes[3].value);
  EXPECT_TRUE(nodes[3].value->empty());
  EXPECT_EQ(nodes[4].parent_id, nodes[1].id);
  EXPECT_EQ(nodes[4].frame_id, nodes[1].frame_id);
  EXPECT_EQ(nodes[5].parent_id, nodes[4].id);
  EXPECT_EQ(nodes[5].role, "slider");
  EXPECT_EQ(nodes[5].value, "November");
  EXPECT_TRUE(nodes[5].interactive);
  EXPECT_FALSE(nodes[5].redacted);
  EXPECT_EQ(nodes[6].value, "****");
  EXPECT_TRUE(nodes[6].redacted);
}

TEST_F(PageTypedDictionaryTest, UnauthorizedNativeSubtreeDoesNotCrossBoundary) {
  auto collected = Sample();
  auto* child =
      content::RenderFrameHostTester::For(main_rfh())->AppendChild("denied");
  data::ContentFrame denied;
  denied.host = child->GetGlobalId();
  denied.frame = child->GetFrameToken();
  collected.frames.push_back(denied);
  collected.apc->document_identifiers["denied-document"] =
      child->GetWeakDocumentPtr();
  auto* iframe = collected.apc->proto.mutable_root_node()->add_children_nodes();
  iframe->mutable_content_attributes()
      ->mutable_iframe_data()
      ->mutable_frame_data()
      ->mutable_document_identifier()->set_serialized_token("denied-document");
  iframe->add_children_nodes()
      ->mutable_content_attributes()
      ->mutable_text_data()
      ->set_text_content("unreadable");
  iframe->mutable_content_attributes()->set_common_ancestor_dom_node_id(2);
  iframe->mutable_children_nodes(0)->mutable_content_attributes()
      ->set_common_ancestor_dom_node_id(2);
  collected.apc->metadata->page_context_values["native-document"][2] =
      "Allowed value";
  collected.apc->metadata->page_context_values["denied-document"][2] =
      "Denied value";
  auto* popup = collected.apc->proto.mutable_popup_window();
  popup->mutable_opener_document_id()->set_serialized_token("denied-document");
  auto* popup_attributes =
      popup->mutable_root_node()->mutable_content_attributes();
  popup_attributes->set_common_ancestor_dom_node_id(3);
  popup_attributes->set_aria_role(proto::AX_ROLE_SLIDER);
  collected.apc->metadata->page_context_values["denied-document"][3] =
      "Denied popup value";
  auto result =
      ToTypedPageContext(std::move(collected), 7, "doc", "https://test", 0);
  ASSERT_TRUE(result.has_value());
  ASSERT_EQ(result->annotated_page_content->nodes.size(), 2u);
  EXPECT_FALSE(result->annotated_page_content->frames[1].accessible);
  EXPECT_EQ(result->annotated_page_content->nodes[1].value, "Allowed value");
}

TEST_F(PageTypedDictionaryTest, ReadableDescendantSurvivesUnreadableParent) {
  auto collected = Sample();
  auto* denied_host =
      content::RenderFrameHostTester::For(main_rfh())->AppendChild("denied");
  auto* allowed_host =
      content::RenderFrameHostTester::For(denied_host)->AppendChild("allowed");
  for (auto* host : {denied_host, allowed_host}) {
    data::ContentFrame frame;
    frame.host = host->GetGlobalId();
    frame.frame = host->GetFrameToken();
    frame.accessible = host == allowed_host;
    collected.frames.push_back(frame);
  }
  auto& native = *collected.apc;
  native.document_identifiers["denied"] = denied_host->GetWeakDocumentPtr();
  native.document_identifiers["allowed"] = allowed_host->GetWeakDocumentPtr();
  auto* root = native.proto.mutable_root_node();
  root->mutable_content_attributes()
      ->mutable_interaction_info()
      ->set_is_focusable(true);
  auto* denied = root->add_children_nodes();
  denied->mutable_content_attributes()
      ->mutable_iframe_data()
      ->mutable_frame_data()
      ->mutable_document_identifier()->set_serialized_token("denied");
  denied->add_children_nodes()
      ->mutable_content_attributes()
      ->mutable_text_data()
      ->set_text_content("Denied text");
  auto* allowed = denied->add_children_nodes();
  allowed->mutable_content_attributes()
      ->mutable_iframe_data()
      ->mutable_frame_data()
      ->mutable_document_identifier()->set_serialized_token("allowed");
  allowed->add_children_nodes()
      ->mutable_content_attributes()
      ->mutable_text_data()
      ->set_text_content("Allowed text");
  for (const char* id : {"denied", "allowed"}) {
    auto metadata = blink::mojom::FrameMetadata::New();
    // Same URL must not substitute for the browser's document authorization.
    metadata->url = GURL("https://example.test/");
    metadata->page_context_document_identifier = id;
    metadata->meta_tags.push_back(blink::mojom::MetaTag::New("source", id));
    native.metadata->frame_metadata.push_back(std::move(metadata));
  }
  auto result =
      ToTypedPageContext(std::move(collected), 7, "doc", "https://test", 0);
  ASSERT_TRUE(result.has_value());
  const auto& nodes = result->annotated_page_content->nodes;
  ASSERT_EQ(nodes.size(), 3u);
  EXPECT_TRUE(nodes[0].label.empty());
  EXPECT_EQ(nodes[2].text, "Allowed text");
  ASSERT_EQ(result->metadata->frames.size(), 2u);
  EXPECT_EQ(result->metadata->frames[1].meta_tags[0].content, "allowed");
}

TEST_F(PageTypedDictionaryTest, NativeTextFilteringKeepsReadableDescendant) {
  data::ContentFrame main;
  data::ContentFrame denied;
  data::ContentFrame allowed;
  main.accessible = true;
  allowed.accessible = true;
  auto text = blink::mojom::InnerTextFrame::New();
  text->token = main.frame;
  text->segments.push_back(blink::mojom::InnerTextSegment::NewText("Main "));
  auto child = blink::mojom::InnerTextFrame::New();
  child->token = denied.frame;
  child->segments.push_back(blink::mojom::InnerTextSegment::NewText("Denied "));
  auto grandchild = blink::mojom::InnerTextFrame::New();
  grandchild->token = allowed.frame;
  grandchild->segments.push_back(
      blink::mojom::InnerTextSegment::NewText("Allowed"));
  child->segments.push_back(
      blink::mojom::InnerTextSegment::NewFrame(std::move(grandchild)));
  text->segments.push_back(
      blink::mojom::InnerTextSegment::NewFrame(std::move(child)));
  auto result =
      data::CreatePageContextInnerText(std::move(text), {main, denied, allowed});
  ASSERT_TRUE(result);
  EXPECT_EQ(result->inner_text, "Main Allowed");
  EXPECT_FALSE(data::CreatePageContextInnerText(nullptr, {main}));
}

TEST_F(PageTypedDictionaryTest, RequestedSubsetAndAllFailed) {
  auto collected = Sample();
  collected.requested = {.inner_text = false,
                         .annotated_page_content = false,
                         .metadata = true};
  auto result =
      ToTypedPageContext(std::move(collected), 1, "d", "https://test", 0);
  ASSERT_TRUE(result.has_value());
  EXPECT_TRUE(result->metadata);
  EXPECT_FALSE(result->inner_text);
  EXPECT_FALSE(result->annotated_page_content);
  collected = Sample();
  collected.inner_text.reset();
  collected.apc = base::unexpected("failed");
  result = ToTypedPageContext(std::move(collected), 1, "d", "https://test", 0);
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), api::PageContextErrorCode::kCollectionFailed);
}
}  // namespace
}  // namespace extensions::hwext
