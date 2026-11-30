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
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/dom/shadow_including_tree_order_traversal.h"
#include "third_party/blink/renderer/core/editing/editing_utilities.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/html/forms/html_option_element.h"
#include "third_party/blink/renderer/core/html/forms/html_select_element.h"
#include "third_party/blink/renderer/core/html_names.h"
#include "third_party/blink/renderer/core/layout/layout_object.h"
#include "third_party/blink/renderer/core/layout/layout_embedded_content.h"

namespace blink {
namespace {
bool ContainsSensitiveNode(const Element& element) {
  if (IsPageContextSensitiveNode(element)) {
    return true;
  }
  for (const Node& node :
       ShadowIncludingTreeOrderTraversal::DescendantsOf(element)) {
    if (const auto* child = DynamicTo<Element>(node);
        child && IsPageContextSensitive(*child)) {
      return true;
    }
  }
  return false;
}
}  // namespace

bool PreparePageContextFrame(LocalFrame& frame,
                             const mojom::blink::PageContextRequest& request) {
  auto* document = frame.GetDocument();
  if (!document) {
    return false;
  }
  for (const auto& identity : request.frames) {
    if (identity->frame != frame.GetLocalFrameToken() ||
        identity->document != document->Token()) {
      continue;
    }
    base::span<const int32_t> fields;
    for (const auto& payment : request.payment_fields) {
      if (payment->frame == identity->frame) {
        fields = payment->nodes;
        break;
      }
    }
    SetPageContextPaymentFields(*document, fields);
    return true;
  }
  return false;
}

const LayoutEmbeddedContent* GetPageContextChildFrame(const LayoutObject& object) {
  const auto* embedded = DynamicTo<LayoutEmbeddedContent>(object);
  return embedded && embedded->ChildFrameView() ? embedded : nullptr;
}

bool IsPageContextSemanticElement(const LayoutObject& object) {
  const auto* element = DynamicTo<Element>(object.GetNode());
  return element && (element->hasAttribute(html_names::kRoleAttr) ||
                     element->hasAttribute(html_names::kAriaLabelAttr) ||
                     element->hasAttribute(html_names::kAriaLabelledbyAttr) ||
                     IsPageContextSensitive(*element));
}

void ProtectPageContextAttributes(
    const LayoutObject& object,
    mojom::blink::AIPageContentAttributes& attributes) {
  const Node* node = object.GetNode();
  if (!node) {
    return;
  }
  const auto* element = DynamicTo<Element>(node);
  bool sensitive = IsPageContextSensitiveNode(*node);
  bool sensitive_popup = false;
  if (auto* frame = object.GetDocument().GetFrame()) {
    if (auto* owner = frame->PagePopupOwner()) {
      sensitive_popup = IsPageContextSensitiveNode(*owner);
    }
  }
  attributes.page_context_sensitive =
      sensitive || (sensitive_popup &&
                    (object.IsText() || attributes.form_control_data));
  sensitive |= sensitive_popup;
  if (element) {
    if (const auto* option = DynamicTo<HTMLOptionElement>(element);
        option && option->IsDisabledFormControl()) {
      if (!attributes.node_interaction_info) {
        attributes.node_interaction_info =
            mojom::blink::AIPageContentNodeInteractionInfo::New();
      }
      attributes.node_interaction_info->is_disabled = true;
    }
    if (attributes.label.empty() &&
        (attributes.iframe_data || element->IsPickerIndicatorElement())) {
      attributes.label = element->FastGetAttribute(html_names::kTitleAttr);
    }
    const auto* sources = element->ElementsFromAttributeOrInternals(
        html_names::kAriaLabelledbyAttr);
    if (sources) {
      for (const auto& source : *sources) {
        if (ContainsSensitiveNode(*source)) {
          attributes.label = "****";
          break;
        }
      }
    }
    if (!attributes.form_control_data) {
      String value = element->getAttribute(html_names::kAriaValuetextAttr);
      if (value.IsNull()) {
        value = element->getAttribute(html_names::kAriaValuenowAttr);
      }
      const bool editable = IsRootEditableElement(*element);
      if (editable) {
        value = ContainsSensitiveNode(*element) ? String("****")
                                               : element->textContent(true);
      }
      if (!value.IsNull() && !attributes.iframe_data) {
        // Semantic values supplement the native node's type-specific data.
        attributes.page_context_value = sensitive ? String("****") : value;
      }
      if (attributes.aria_role == ax::mojom::blink::Role::kUnknown) {
        if (element->IsLink()) {
          attributes.aria_role = ax::mojom::blink::Role::kLink;
        } else if (const auto* option = DynamicTo<HTMLOptionElement>(element)) {
          const auto* select = option->OwnerSelectElement();
          attributes.aria_role = select && select->UsesMenuList()
                                     ? ax::mojom::blink::Role::kMenuListOption
                                     : ax::mojom::blink::Role::kListBoxOption;
        } else if (editable) {
          attributes.aria_role = ax::mojom::blink::Role::kTextField;
        }
      }
    }
  }
  if (!sensitive) {
    return;
  }
  attributes.label = "****";
  if (attributes.text_info) {
    attributes.text_info->text_content = "****";
  }
  if (attributes.form_control_data) {
    attributes.form_control_data->field_value = "****";
    attributes.form_control_data->placeholder = "****";
    for (auto& option : attributes.form_control_data->select_options) {
      option->value = "****";
      option->text = "****";
    }
  }
}

bool PageContextSkipsDescendants(const LayoutObject& object, bool native_skip) {
  // Keep native password skips. Other sensitive descendants need their own
  // geometry outside a container; ProtectPageContextAttributes masks their text.
  // SVG descendants can contain focusable links, controls and ARIA roles.
  return object.IsSVGRoot() ? false : native_skip;
}

}  // namespace blink
