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

#include "arkweb/chromium_ext/components/optimization_guide/content/browser/page_context_collection.h"

#include <algorithm>

#include "components/optimization_guide/content/browser/autofill_annotations_provider.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/mojom/content_extraction/inner_text.mojom.h"

namespace hwext::page_context {

namespace {
void FilterText(blink::mojom::InnerTextFrame& frame,
                const std::vector<ContentFrame>& frames) {
  const bool readable = std::ranges::any_of(frames, [&](const auto& candidate) {
    return candidate.accessible && candidate.frame == frame.token;
  });
  std::erase_if(frame.segments, [&](auto& segment) {
    if (segment->is_frame()) {
      FilterText(*segment->get_frame(), frames);
      return false;
    }
    return !readable;
  });
}
}  // namespace

std::unique_ptr<content_extraction::InnerTextResult> CreatePageContextInnerText(
    blink::mojom::InnerTextFramePtr frame, const std::vector<ContentFrame>& frames) {
  if (!content_extraction::internal::IsInnerTextFrameValid(frame)) {
    return nullptr;
  }
  FilterText(*frame, frames);
  return content_extraction::internal::CreateInnerTextResult(*frame);
}

std::vector<int32_t> GetPageContextPaymentFields(content::RenderFrameHost& frame) {
  auto* provider = optimization_guide::AutofillAnnotationsProvider::GetFor(
      content::WebContents::FromRenderFrameHost(&frame));
  return provider ? provider->GetPageContextPaymentFields(frame)
                  : std::vector<int32_t>();
}

}  // namespace hwext::page_context
