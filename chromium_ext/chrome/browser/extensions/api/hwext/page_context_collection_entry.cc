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

#include <limits>

#include "base/barrier_closure.h"
#include "base/functional/bind.h"
#include "chrome/browser/page_content_annotations/multi_source_page_context_fetcher.h"
#include "content/public/browser/web_contents.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "services/service_manager/public/cpp/interface_provider.h"
#include "third_party/blink/public/mojom/content_extraction/ai_page_content.mojom.h"
#include "third_party/blink/public/mojom/content_extraction/inner_text.mojom.h"

namespace hwext::page_context {

void CollectPageContext(content::WebContents& web_contents,
                        RequestedFields requested,
                        std::vector<ContentFrame> frames,
                        ContentCollectionCallback callback) {
  auto collected = std::make_unique<CollectedPageContext>();
  collected->requested = requested;
  collected->frames = std::move(frames);
  auto* output = collected.get();
  auto done = base::BarrierClosure(
      2, base::BindOnce(
             [](ContentCollectionCallback callback,
                std::unique_ptr<CollectedPageContext> collected) {
               std::move(callback).Run(std::move(*collected));
             },
             std::move(callback), std::move(collected)));
  auto request = blink::mojom::PageContextRequest::New();
  for (const auto& frame : output->frames) {
    request->frames.push_back(
        blink::mojom::PageContextFrameIdentity::New(frame.frame, frame.document));
    request->payment_fields.push_back(
        blink::mojom::PageContextPaymentFields::New(frame.frame,
                                                  frame.payment_fields));
  }
  if (requested.annotated_page_content || requested.metadata) {
    page_content_annotations::FetchPageContextOptions options;
    options.annotated_page_content_options =
        optimization_guide::ActionableAIPageContentOptions(true);
    options.annotated_page_content_options->page_context = request.Clone();
    if (requested.metadata) {
      options.annotated_page_content_options->max_meta_elements =
          std::numeric_limits<int32_t>::max();
    }
    page_content_annotations::FetchPageContext(
        web_contents, options, nullptr,
        base::BindOnce(
            [](CollectedPageContext* output, base::RepeatingClosure done,
               page_content_annotations::FetchPageContextResultCallbackArg result) {
              if (result.has_value()) {
                output->apc =
                    std::move(result.value()->annotated_page_content_result);
              } else {
                output->apc = base::unexpected("document changed");
              }
              done.Run();
            },
            output, done));
  } else {
    done.Run();
  }
  if (!requested.inner_text) {
    done.Run();
    return;
  }
  mojo::Remote<blink::mojom::InnerTextAgent> agent;
  web_contents.GetPrimaryMainFrame()->GetRemoteInterfaces()->GetInterface(
      agent.BindNewPipeAndPassReceiver());
  auto params = blink::mojom::InnerTextParams::New();
  params->page_context = std::move(request);
  auto* endpoint = agent.get();
  endpoint->GetInnerText(
      std::move(params),
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          base::BindOnce(
              [](CollectedPageContext* output, base::RepeatingClosure done,
                 mojo::Remote<blink::mojom::InnerTextAgent> agent,
                 blink::mojom::InnerTextFramePtr frame) {
                output->inner_text =
                    CreatePageContextInnerText(std::move(frame), output->frames);
                done.Run();
              },
              output, done, std::move(agent)),
          nullptr));
}

}  // namespace hwext::page_context
