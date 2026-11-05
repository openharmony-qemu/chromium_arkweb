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

#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/hwext_api_service.h"

#include <algorithm>

#include "arkweb/build/features/features.h"
#include "base/feature_list.h"
#include "base/no_destructor.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/render_frame_host.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_factory.h"
#include "extensions/browser/extension_util.h"
#include "extensions/browser/process_manager_factory.h"
#include "extensions/common/permissions/permissions_data.h"
#include "arkweb/chromium_ext/components/hwext/page_context/features.h"

#if BUILDFLAG(ARKWEB_ARKWEB_EXTENSIONS)
#include "ohos_nweb/src/cef_delegate/nweb_extension_tab_cef_delegate.h"
#include "ohos_nweb/src/cef_delegate/nweb_extension_utils.h"
#endif

namespace extensions::hwext {

HwextApiService::HwextApiService(content::BrowserContext* context)
    : context_(context) {
  ExtensionRegistry::Get(context_)->AddObserver(this);
}

HwextApiService::~HwextApiService() = default;

BrowserContextKeyedAPIFactory<HwextApiService>*
HwextApiService::GetFactoryInstance() {
  static base::NoDestructor<BrowserContextKeyedAPIFactory<HwextApiService>> factory;
  return factory.get();
}

HwextApiService* HwextApiService::Get(content::BrowserContext* context) {
  return BrowserContextKeyedAPIFactory<HwextApiService>::Get(context);
}

base::WeakPtr<PageContextRequest> HwextApiService::Start(
    scoped_refptr<const Extension> extension, int tab_id,
    PageContextRequest::Kind kind,
    ::hwext::page_context::RequestedFields fields,
    base::RepeatingCallback<bool()> caller_current,
    PageContextRequest::Response response) {
  auto fail = [&](const char* error) -> base::WeakPtr<PageContextRequest> {
    std::move(response).Run(base::unexpected(std::string(error)));
    return {};
  };
  if (!context_ || !base::FeatureList::IsEnabled(::hwext::kPageContext)) {
    return fail("service_unavailable");
  }
  if (!extension ||
      ExtensionRegistry::Get(context_)->enabled_extensions().GetByID(
          extension->id()) != extension.get() ||
      !extension->permissions_data()->HasAPIPermission("hwext.pageContext")) {
    return fail("permission_denied");
  }
  if (!caller_current.Run()) {
    return fail("service_unavailable");
  }
  const bool include_incognito =
      util::CanCrossIncognito(extension.get(), context_);
#if BUILDFLAG(ARKWEB_ARKWEB_EXTENSIONS)
  // The host may remove its tab before the WebContents is destroyed.
  if (!OHOS::NWeb::NWebExtensionTabCefDelegate::GetTab(
          tab_id, OHOS::NWeb::GetExtensionContextType(context_),
          include_incognito)) {
    return fail("tab_not_found");
  }
#endif
  content::WebContents* contents = nullptr;
  if (!ExtensionTabUtil::GetTabById(
          tab_id, context_, include_incognito, &contents) || !contents) {
    return fail("tab_not_found");
  }
  auto* main_frame = contents->GetPrimaryMainFrame();
  if (!main_frame || !main_frame->IsActive()) {
    return fail("document_changed");
  }
  if (!PageContextRequest::CanReadFrame(*extension, tab_id, *main_frame)) {
    return fail("permission_denied");
  }
  if (!HasCapacity(*extension, *contents)) {
    return fail("quota_exceeded");
  }
  auto request = base::MakeRefCounted<PageContextRequest>(
      weak_factory_.GetWeakPtr(), context_, std::move(extension), *contents,
      tab_id, kind, fields, std::move(caller_current), std::move(response));
  auto weak = request->GetWeakPtr();
  requests_.push_back(request);
  request->Start();
  return weak;
}

bool HwextApiService::HasCapacity(const Extension& extension,
                                  content::WebContents& contents) const {
  return std::ranges::count_if(requests_, [&](const auto& request) {
           return request->extension().id() == extension.id();
         }) < 2 && !PageContextRequest::IsTabBusy(contents);
}

void HwextApiService::Retire(PageContextRequest* request) {
  std::erase_if(requests_,
                [request](const auto& active) { return active.get() == request; });
}

void HwextApiService::Shutdown() {
  ExtensionRegistry::Get(context_)->RemoveObserver(this);
  context_ = nullptr;
  weak_factory_.InvalidateWeakPtrs();
  auto requests = std::move(requests_);
  for (const auto& request : requests) {
    request->ContextShutdown();
  }
}

void HwextApiService::OnExtensionUnloaded(content::BrowserContext*,
                                         const Extension* extension,
                                         UnloadedExtensionReason) {
  auto requests = requests_;
  for (const auto& request : requests) {
    if (&request->extension() == extension) {
      request->Cancel("permission_denied");
    }
  }
}

}  // namespace extensions::hwext

namespace extensions {
void BrowserContextFactoryDependencies<hwext::HwextApiService>::
    DeclareFactoryDependencies(
        BrowserContextKeyedAPIFactory<hwext::HwextApiService>* factory) {
  factory->DependsOn(ExtensionRegistryFactory::GetInstance());
  factory->DependsOn(ProcessManagerFactory::GetInstance());
}
}  // namespace extensions
