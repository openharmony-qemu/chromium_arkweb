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

#include "arkweb/chromium_ext/third_party/blink/renderer/core/page_context_sensitive_node.h"

#include <algorithm>

#include "arkweb/chromium_ext/components/hwext/page_context/redaction_rules.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/dom/dom_node_ids.h"
#include "third_party/blink/renderer/core/html/forms/html_input_element.h"
#include "third_party/blink/renderer/core/html_names.h"

namespace blink {
namespace {
bool IsAutofillPayment(const Element& element) {
  const auto& fields = element.GetDocument().PageContextPaymentFields();
  return std::ranges::find(fields, DOMNodeIds::ExistingIdForNode(&element)) !=
         fields.end();
}
}  // namespace

void SetPageContextPaymentFields(Document& document,
                                 base::span<const int32_t> ids) {
  document.SetPageContextPaymentFields(Vector<int32_t>(ids));
}

bool IsPageContextSensitive(const Element& element) {
  const auto* input = DynamicTo<HTMLInputElement>(element);
  const std::string type = input
      ? element.FastGetAttribute(html_names::kTypeAttr).Utf8() : std::string();
  const std::string autocomplete =
      element.FastGetAttribute(html_names::kAutocompleteAttr).Utf8();
  return hwext::page_context::IsSensitive(
      {.type = type, .autocomplete = autocomplete,
       .was_password = input && input->HasBeenPasswordField(),
       .autofill_payment = IsAutofillPayment(element)});
}

bool IsPageContextSensitiveNode(const Node& node) {
  for (const Node* current = &node; current;
       current = current->ParentOrShadowHostNode()) {
    if (const auto* element = DynamicTo<Element>(current);
        element && IsPageContextSensitive(*element)) {
      return true;
    }
  }
  return false;
}

}  // namespace blink
