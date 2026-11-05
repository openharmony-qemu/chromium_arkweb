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

#ifndef ARKWEB_CHROMIUM_EXT_COMPONENTS_OPTIMIZATION_GUIDE_CONTENT_BROWSER_PAGE_CONTEXT_COLLECTION_H_
#define ARKWEB_CHROMIUM_EXT_COMPONENTS_OPTIMIZATION_GUIDE_CONTENT_BROWSER_PAGE_CONTEXT_COLLECTION_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "components/content_extraction/content/browser/inner_text.h"
#include "components/optimization_guide/content/browser/page_content_proto_provider.h"
#include "content/public/browser/global_routing_id.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "arkweb/chromium_ext/third_party/blink/public/mojom/content_extraction/page_context.mojom.h"

namespace hwext::page_context {

struct RequestedFields {
  bool inner_text = true;
  bool annotated_page_content = true;
  bool metadata = true;
};

// Browser permissions determine accessible; identities only detect replacement.
struct ContentFrame {
  content::GlobalRenderFrameHostId host;
  blink::LocalFrameToken frame;
  blink::DocumentToken document;
  std::optional<blink::LocalFrameToken> parent;
  bool accessible = false;
  std::vector<int32_t> payment_fields;
};

std::vector<int32_t> GetPageContextPaymentFields(content::RenderFrameHost& frame);

struct CollectedPageContext {
  RequestedFields requested;
  std::vector<ContentFrame> frames;
  std::unique_ptr<content_extraction::InnerTextResult> inner_text;
  optimization_guide::AIPageContentResultOrError apc =
      base::unexpected("not requested");
};

// Apply page grants to native segments before the native string merge.
std::unique_ptr<content_extraction::InnerTextResult> CreatePageContextInnerText(
    blink::mojom::InnerTextFramePtr frame, const std::vector<ContentFrame>& frames);

using ContentCollectionCallback = base::OnceCallback<void(CollectedPageContext)>;

void CollectPageContext(content::WebContents& web_contents,
                        RequestedFields requested,
                        std::vector<ContentFrame> frames,
                        ContentCollectionCallback callback);

}  // namespace hwext::page_context

#endif  // ARKWEB_CHROMIUM_EXT_COMPONENTS_OPTIMIZATION_GUIDE_CONTENT_BROWSER_PAGE_CONTEXT_COLLECTION_H_
