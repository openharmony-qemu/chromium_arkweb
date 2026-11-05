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
#ifndef COMPONENTS_AUTOFILL_CONTENT_BROWSER_INTEGRATORS_GLIC_AUTOFILL_ANNOTATIONS_PROVIDER_IMPL_H_
#error "Include only from autofill_annotations_provider_impl.cc."
#endif

#include <algorithm>

#include "components/autofill/content/browser/content_autofill_driver_factory.h"

namespace optimization_guide {
std::vector<int32_t> AutofillAnnotationsProviderImpl::GetPageContextPaymentFields(
    content::RenderFrameHost& frame) {
  std::vector<int32_t> fields;
  auto* factory = autofill::ContentAutofillDriverFactory::FromWebContents(
      content::WebContents::FromRenderFrameHost(&frame));
  if (!factory) {
    return fields;
  }
  const LocalFrameToken token(frame.GetFrameToken().value());
  for (auto* driver : factory->GetExistingDrivers()) {
    if (driver->GetLifecycleState() !=
        autofill::AutofillDriver::LifecycleState::kActive) {
      continue;
    }
    // Flattened forms belong to their host manager; their fields can belong
    // to several renderer frames. Use each field's identity for routing.
    for (const auto& [id, form] : driver->GetAutofillManager().form_structures()) {
      for (const auto& field : form->fields()) {
        if (field->global_id().frame_token == token &&
            GetRedactionReason(field->Type().GetTypes()) ==
                AutofillFieldRedactionReason::kShouldRedactForPayments) {
          fields.push_back(field->global_id().renderer_id.value());
        }
      }
    }
  }
  std::ranges::sort(fields);
  fields.erase(std::unique(fields.begin(), fields.end()), fields.end());
  return fields;
}

}  // namespace optimization_guide
