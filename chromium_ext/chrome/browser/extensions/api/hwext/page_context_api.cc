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

#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/page_context_api.h"

#include "base/functional/bind.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/weak_document_ptr.h"
#include "extensions/browser/process_manager.h"
#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/hwext_api_service.h"
#include "arkweb/chromium_ext/chrome/common/extensions/api/hwext_page_context.h"

namespace extensions {
namespace {

base::RepeatingCallback<bool()> CallerCurrent(ExtensionFunction& function) {
  if (auto* frame = function.render_frame_host()) {
    return base::BindRepeating([](content::WeakDocumentPtr document) {
      auto* current = document.AsRenderFrameHostIfValid();
      return current && current->IsActive();
    }, frame->GetWeakDocumentPtr());
  }
  auto* manager = ProcessManager::Get(function.browser_context());
  if (function.worker_id() && manager->HasServiceWorker(*function.worker_id())) {
    return base::BindRepeating(
        [](content::BrowserContext* context, WorkerId worker, base::Uuid id) {
          auto* manager = ProcessManager::Get(context);
          return manager->HasServiceWorker(worker) &&
                 manager->GetContextIdForWorker(worker) == id;
        }, function.browser_context(), *function.worker_id(),
        manager->GetContextIdForWorker(*function.worker_id()));
  }
  return base::BindRepeating([] { return false; });
}

}  // namespace

ExtensionFunction::ResponseAction
HwextPageContextGetPageContextFunction::Run() {
  using namespace api::hwext_page_context;
  auto params = GetPageContext::Params::Create(args());
  if (!params || params->tab_id < 0 || (params->options && params->options->fields &&
                  params->options->fields->empty())) {
    return RespondNow(Error("invalid_argument"));
  }
  ::hwext::page_context::RequestedFields fields;
  if (params->options && params->options->fields) {
    fields = {false, false, false};
    for (auto field : *params->options->fields) {
      fields.inner_text |= field == PageContextField::kInnerText;
      fields.annotated_page_content |=
          field == PageContextField::kAnnotatedPageContent;
      fields.metadata |= field == PageContextField::kMetadata;
    }
  }
  request_ = hwext::HwextApiService::Get(browser_context())->Start(
      extension(), params->tab_id, hwext::PageContextRequest::Kind::kContent,
      fields, CallerCurrent(*this),
      base::BindOnce(
          [](scoped_refptr<HwextPageContextGetPageContextFunction> self,
             base::expected<base::Value::List, std::string> result) {
            if (result.has_value()) {
              self->Respond(self->ArgumentList(std::move(*result)));
            } else {
              self->Respond(self->Error(std::move(result.error())));
            }
          },
          base::WrapRefCounted(this)));
  return did_respond() ? AlreadyResponded() : RespondLater();
}

void HwextPageContextGetPageContextFunction::OnBrowserContextShutdown() {
  if (request_) {
    request_->ContextShutdown();
  }
}

ExtensionFunction::ResponseAction
HwextPageContextGetImageDataFunction::Run() {
  using namespace api::hwext_page_context;
  auto params = GetImageData::Params::Create(args());
  if (!params || params->tab_id < 0) {
    return RespondNow(Error("invalid_argument"));
  }
  auto kind = params->options.type == ImageDataType::kPdf
                  ? hwext::PageContextRequest::Kind::kPdf
                  : hwext::PageContextRequest::Kind::kScreenshot;
  request_ = hwext::HwextApiService::Get(browser_context())->Start(
      extension(), params->tab_id, kind, {}, CallerCurrent(*this),
      base::BindOnce(
          [](scoped_refptr<HwextPageContextGetImageDataFunction> self,
             base::expected<base::Value::List, std::string> result) {
            if (result.has_value()) {
              self->Respond(self->ArgumentList(std::move(*result)));
            } else {
              self->Respond(self->Error(std::move(result.error())));
            }
          },
          base::WrapRefCounted(this)));
  return did_respond() ? AlreadyResponded() : RespondLater();
}

void HwextPageContextGetImageDataFunction::OnBrowserContextShutdown() {
  if (request_) {
    request_->ContextShutdown();
  }
}

}  // namespace extensions
