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
#error "Include only from autofill_annotations_provider_impl_unittest.cc."
#endif

#include "components/autofill/core/browser/foundations/autofill_manager_test_api.h"
#include "content/public/test/navigation_simulator.h"
#include "content/public/test/test_renderer_host.h"

namespace optimization_guide {
TEST_F(AutofillAnnotationsProviderImplTest,
       PageContextPaymentFieldsUseCurrentCaches) {
  auto* main_frame = contents()->GetPrimaryMainFrame();
  auto* child = content::NavigationSimulator::NavigateAndCommitFromDocument(
      GURL("https://a.test/payment"),
      content::RenderFrameHostTester::For(main_frame)->AppendChild("payment"));
  auto* child_manager = autofill_manager_injector_[child];
  ASSERT_TRUE(child_manager);
  auto* provider = AutofillAnnotationsProvider::GetFor(contents());
  ASSERT_TRUE(provider);
  auto add_form = [this](content::RenderFrameHost* owner,
                         content::RenderFrameHost* field_frame) {
    FormData form = autofill::test::GetFormData(
        {.fields = {{.host_frame = LocalFrameToken(
                         field_frame->GetFrameToken().value())}},
         .host_frame = LocalFrameToken(owner->GetFrameToken().value())});
    autofill_manager_injector_[owner]->AddSeenForm(
        form, {autofill::CREDIT_CARD_NUMBER});
    return form;
  };
  const auto main_form = add_form(main_frame, main_frame);
  const auto flattened = add_form(main_frame, child);
  const auto child_form = add_form(child, child);
  EXPECT_THAT(
      provider->GetPageContextPaymentFields(*main_frame),
      testing::ElementsAre(main_form.fields()[0].renderer_id().value()));
  EXPECT_THAT(provider->GetPageContextPaymentFields(*child),
              testing::UnorderedElementsAre(
                  flattened.fields()[0].renderer_id().value(),
                  child_form.fields()[0].renderer_id().value()));

  autofill::test_api(*child_manager).ClearFormStructures();
  EXPECT_THAT(
      provider->GetPageContextPaymentFields(*child),
      testing::ElementsAre(flattened.fields()[0].renderer_id().value()));
  autofill::test_api(*autofill_manager()).ClearFormStructures();
  EXPECT_TRUE(provider->GetPageContextPaymentFields(*main_frame).empty());
  EXPECT_TRUE(provider->GetPageContextPaymentFields(*child).empty());
  autofill_manager()->AddSeenForm(main_form, {autofill::UNKNOWN_TYPE});
  EXPECT_TRUE(provider->GetPageContextPaymentFields(*main_frame).empty());
  autofill_manager()->AddSeenForm(main_form, {autofill::CREDIT_CARD_NUMBER});
  EXPECT_THAT(
      provider->GetPageContextPaymentFields(*main_frame),
      testing::ElementsAre(main_form.fields()[0].renderer_id().value()));
}
}  // namespace optimization_guide
