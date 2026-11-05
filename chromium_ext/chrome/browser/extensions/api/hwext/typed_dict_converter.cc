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

#include <map>
#include <optional>
#include <set>

#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "content/public/browser/render_frame_host.h"

namespace extensions::hwext {
namespace {
namespace api = extensions::api::hwext_page_context;
namespace data = ::hwext::page_context;
namespace proto = optimization_guide::proto;

std::string Role(const proto::ContentAttributes& attributes) {
  if (attributes.has_aria_role() &&
      attributes.aria_role() != proto::AX_ROLE_UNKNOWN &&
      attributes.aria_role() != proto::AX_ROLE_NONE) {
    if (attributes.aria_role() == proto::AX_ROLE_LISTBOXOPTION ||
        attributes.aria_role() == proto::AX_ROLE_MENULISTOPTION) {
      return "option";
    }
    return base::ToLowerASCII(proto::AXRole_Name(attributes.aria_role()).substr(8));
  }
  if (attributes.has_form_control_data()) {
    switch (attributes.form_control_data().form_control_type()) {
      case proto::FORM_CONTROL_TYPE_INPUT_CHECKBOX:
        return "checkbox";
      case proto::FORM_CONTROL_TYPE_INPUT_RADIO:
        return "radio";
      case proto::FORM_CONTROL_TYPE_INPUT_NUMBER:
        return "spinbutton";
      case proto::FORM_CONTROL_TYPE_INPUT_SEARCH:
        return "searchbox";
      case proto::FORM_CONTROL_TYPE_INPUT_COLOR:
        return "colorwell";
      case proto::FORM_CONTROL_TYPE_INPUT_DATE:
        return "date";
      case proto::FORM_CONTROL_TYPE_INPUT_DATETIME_LOCAL:
        return "datetime";
      case proto::FORM_CONTROL_TYPE_FIELDSET:
        return "group";
      case proto::FORM_CONTROL_TYPE_OUTPUT:
        return "status";
      case proto::FORM_CONTROL_TYPE_SELECT_ONE:
        return "combobox";
      case proto::FORM_CONTROL_TYPE_SELECT_MULTIPLE:
        return "listbox";
      case proto::FORM_CONTROL_TYPE_INPUT_RANGE:
        return "slider";
      case proto::FORM_CONTROL_TYPE_BUTTON_BUTTON:
      case proto::FORM_CONTROL_TYPE_BUTTON_SUBMIT:
      case proto::FORM_CONTROL_TYPE_BUTTON_RESET:
      case proto::FORM_CONTROL_TYPE_BUTTON_POPOVER:
      case proto::FORM_CONTROL_TYPE_INPUT_BUTTON:
      case proto::FORM_CONTROL_TYPE_INPUT_IMAGE:
      case proto::FORM_CONTROL_TYPE_INPUT_FILE:
      case proto::FORM_CONTROL_TYPE_INPUT_RESET:
      case proto::FORM_CONTROL_TYPE_INPUT_SUBMIT:
        return "button";
      default:
        return "textbox";
    }
  }
  if (attributes.attribute_type() == proto::CONTENT_ATTRIBUTE_ANCHOR) {
    return "link";
  }
  return base::ToLowerASCII(
      proto::ContentAttributeType_Name(attributes.attribute_type()).substr(18));
}

std::string Text(const proto::ContentNode& source,
                 std::optional<int> excluded_control = std::nullopt) {
  const auto& attributes = source.content_attributes();
  // Accessible names do not incorporate another document's content.
  if (attributes.has_iframe_data() ||
      (excluded_control && attributes.has_common_ancestor_dom_node_id() &&
       attributes.common_ancestor_dom_node_id() == *excluded_control)) {
    return {};
  }
  std::string result = attributes.text_data().text_content();
  for (const auto& child : source.children_nodes()) {
    result += Text(child, excluded_control);
  }
  return result;
}

class Projection {
 public:
  explicit Projection(data::CollectedPageContext& input) : input_(input) {
    if (!input.apc.has_value()) {
      return;
    }
    for (const auto& [identifier, document] : input.apc->document_identifiers) {
      auto* host = document.AsRenderFrameHostIfValid();
      if (!host) {
        continue;
      }
      for (const auto& frame : input.frames) {
        if (frame.accessible && frame.host == host->GetGlobalId()) {
          documents_[identifier] = &frame;
          break;
        }
      }
    }
  }

  api::AnnotatedPageContent Apc() {
    api::AnnotatedPageContent result;
    for (const auto& frame : input_.frames) {
      api::PageFrame output;
      output.id = frame.frame.ToString();
      output.accessible = frame.accessible;
      if (frame.parent) {
        output.parent_id = frame.parent->ToString();
      }
      if (frame.accessible) {
        output.document_id = frame.document.ToString();
      }
      result.frames.push_back(std::move(output));
    }
    const auto& apc = input_.apc->proto;
    AddNative(apc.root_node(),
              apc.main_frame_data().document_identifier().serialized_token(),
              std::nullopt, result);
    if (apc.has_popup_window()) {
      const auto& popup = apc.popup_window();
      const auto& document = popup.opener_document_id().serialized_token();
      if (auto frame = documents_.find(document); frame != documents_.end()) {
        const std::string opener = NodeId(
            frame->second->frame.ToString(),
            popup.opener_common_ancestor_dom_node_id());
        AddNative(
            popup.root_node(), document,
            ids_.contains(opener) ? std::make_optional(opener) : std::nullopt,
            result);
      }
    }
    for (auto& node : result.nodes) {
      if (node.label.empty()) {
        if (auto label = labels_.find(node.id); label != labels_.end()) {
          node.label = label->second.associated_label.empty()
                           ? label->second.fallback_text
                           : label->second.associated_label;
        }
        if (node.label.empty() && node.role == "button" && node.value) {
          node.label = *node.value;
        }
      }
    }
    return result;
  }

  api::PageMetadata Metadata(const std::string& origin) const {
    api::PageMetadata metadata;
    const auto& apc = input_.apc->proto;
    metadata.title = apc.main_frame_data().title();
    metadata.origin = origin;
    // Metadata uses the same browser-assigned document identities as APC.
    for (const auto& source : input_.apc->metadata->frame_metadata) {
      if (!source->page_context_document_identifier ||
          !documents_.contains(*source->page_context_document_identifier)) {
        continue;
      }
      api::PageFrameMetadata frame;
      frame.url = source->url.spec();
      for (const auto& tag : source->meta_tags) {
        api::PageMetaTag entry;
        entry.name = tag->name;
        entry.content = tag->content;
        frame.meta_tags.push_back(std::move(entry));
      }
      metadata.frames.push_back(std::move(frame));
    }
    return metadata;
  }

 private:
  static std::string NodeId(const std::string& frame, int id) {
    return frame + ":" + base::NumberToString(id);
  }

  void AddNative(const proto::ContentNode& source,
                 const std::string& document,
                 std::optional<std::string> parent,
                 api::AnnotatedPageContent& result) {
    auto& nodes = result.nodes;
    const auto& attributes = source.content_attributes();
    std::string child_document = document;
    if (attributes.has_iframe_data() && attributes.iframe_data().has_frame_data()) {
      child_document = attributes.iframe_data()
                           .frame_data()
                           .document_identifier()
                           .serialized_token();
    }
    auto frame = documents_.find(document);
    if (frame == documents_.end()) {
      // An unreadable parent does not revoke a readable descendant's grant.
      for (const auto& child : source.children_nodes()) {
        AddNative(child, child_document, parent, result);
      }
      return;
    }
    api::PageContentNode node;
    node.frame_id = frame->second->frame.ToString();
    node.id = attributes.has_common_ancestor_dom_node_id()
                  ? NodeId(node.frame_id, attributes.common_ancestor_dom_node_id())
                  : node.frame_id + ":layout:" + base::NumberToString(nodes.size());
    // Layout fragments can refer to the same DOM node.
    if (!ids_.emplace(node.id).second) {
      node.id += ":part:" + base::NumberToString(nodes.size());
    }
    node.parent_id = std::move(parent);
    node.role = Role(attributes);
    node.label = attributes.label();
    // The containing document has already passed the browser's frame grants.
    const auto& values = input_.apc->metadata->page_context_values;
    auto document_values = values.find(document);
    if (attributes.has_common_ancestor_dom_node_id() &&
        document_values != values.end()) {
      auto value = document_values->second.find(
          attributes.common_ancestor_dom_node_id());
      if (value != document_values->second.end()) {
        node.value = value->second;
      }
    }
    node.interactive =
        node.value.has_value() || attributes.has_form_control_data() ||
        node.role == "link" ||
        attributes.interaction_info().is_focusable() ||
        !attributes.interaction_info().clickability_reasons().empty();
    node.disabled = attributes.interaction_info().is_disabled();
    node.redacted = node.label == "****" || node.value == "****";
    if (node.redacted && node.value) {
      node.value = "****";
    }
    if (attributes.has_text_data()) {
      node.text = attributes.text_data().text_content();
    }
    if (attributes.has_form_control_data()) {
      const auto& control = attributes.form_control_data();
      node.redacted |=
          control.field_value() == "****" ||
          control.redaction_decision() ==
              proto::REDACTION_DECISION_REDACTED_HAS_BEEN_PASSWORD ||
          control.redaction_decision() ==
              proto::REDACTION_DECISION_REDACTED_IS_SENSITIVE_PAYMENT_FIELD;
      node.value = node.redacted ? "****" : control.field_value();
      if (control.has_is_checked() &&
          (control.form_control_type() ==
               proto::FORM_CONTROL_TYPE_INPUT_CHECKBOX ||
           control.form_control_type() ==
               proto::FORM_CONTROL_TYPE_INPUT_RADIO)) {
        node.checked = control.is_checked();
      }
      if (!node.redacted &&
          (control.form_control_type() == proto::FORM_CONTROL_TYPE_SELECT_ONE ||
           control.form_control_type() ==
               proto::FORM_CONTROL_TYPE_SELECT_MULTIPLE)) {
        node.value = "";
        for (const auto& option : control.select_options()) {
          if (option.is_selected()) {
            node.value = option.value();
            break;
          }
        }
      }
    }
    if (attributes.has_label_for_dom_node_id()) {
      auto& label =
          labels_[NodeId(node.frame_id, attributes.label_for_dom_node_id())]
              .associated_label;
      const auto text = base::CollapseWhitespaceASCII(
          Text(source, attributes.label_for_dom_node_id()), true);
      if (!label.empty() && !text.empty()) {
        label += " ";
      }
      label += text;
    }
    if (node.label.empty() && node.interactive) {
      labels_[node.id].fallback_text = Text(source);
    }
    const std::string id = node.id;
    nodes.push_back(std::move(node));
    for (const auto& child : source.children_nodes()) {
      AddNative(child, child_document, id, result);
    }
  }

  data::CollectedPageContext& input_;
  std::map<std::string, const data::ContentFrame*> documents_;
  std::set<std::string> ids_;
  struct LabelChoices {
    std::string associated_label;
    std::string fallback_text;
  };
  std::map<std::string, LabelChoices> labels_;
};
}  // namespace

base::expected<api::PageContextResult, api::PageContextErrorCode>
ToTypedPageContext(data::CollectedPageContext collected, int tab_id,
                   const std::string& document_id, const std::string& origin,
                   double captured_at) {
  api::PageContextResult result;
  result.tab_id = tab_id;
  result.document_id = document_id;
  result.captured_at = captured_at;
  Projection projection(collected);
  auto omit = [&result](api::PageContextField field) {
    api::PageContextOmission omission;
    omission.field = field;
    omission.reason = api::PageContextOmissionReason::kCollectionFailed;
    result.omissions.push_back(std::move(omission));
  };
  if (collected.requested.inner_text) {
    if (collected.inner_text) {
      api::PageInnerText text;
      text.text = std::move(collected.inner_text->inner_text);
      text.truncated = false;
      result.inner_text = std::move(text);
    } else {
      omit(api::PageContextField::kInnerText);
    }
  }
  if (collected.requested.annotated_page_content) {
    if (collected.apc.has_value()) {
      result.annotated_page_content = projection.Apc();
    } else {
      omit(api::PageContextField::kAnnotatedPageContent);
    }
  }
  if (collected.requested.metadata) {
    if (collected.apc.has_value()) {
      result.metadata = projection.Metadata(origin);
    } else {
      omit(api::PageContextField::kMetadata);
    }
  }
  if (!result.inner_text && !result.annotated_page_content && !result.metadata) {
    return base::unexpected(api::PageContextErrorCode::kCollectionFailed);
  }
  return result;
}

}  // namespace extensions::hwext
