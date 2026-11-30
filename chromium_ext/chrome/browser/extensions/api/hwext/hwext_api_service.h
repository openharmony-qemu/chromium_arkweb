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

#ifndef ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_HWEXT_API_SERVICE_H_
#define ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_HWEXT_API_SERVICE_H_

#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "extensions/browser/browser_context_keyed_api_factory.h"
#include "extensions/browser/extension_registry_observer.h"
#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/page_context_request.h"

namespace extensions::hwext {

class HwextApiService : public BrowserContextKeyedAPI,
                        public ExtensionRegistryObserver {
 public:
  explicit HwextApiService(content::BrowserContext* context);
  ~HwextApiService() override;
  static BrowserContextKeyedAPIFactory<HwextApiService>* GetFactoryInstance();
  static HwextApiService* Get(content::BrowserContext* context);

  base::WeakPtr<PageContextRequest> Start(
      scoped_refptr<const Extension> extension,
      int tab_id,
      PageContextRequest::Kind kind,
      ::hwext::page_context::RequestedFields fields,
      base::RepeatingCallback<bool()> caller_current,
      PageContextRequest::Response response);
  void Retire(PageContextRequest* request);
  void Shutdown() override;

 private:
  friend class PageContextRequestTestPeer;
  friend class BrowserContextKeyedAPIFactory<HwextApiService>;
  static const char* service_name() { return "HwextPageContext"; }
  static constexpr bool kServiceHasOwnInstanceInIncognito = true;
  static constexpr bool kServiceIsCreatedWithBrowserContext = false;
  bool HasCapacity(const Extension& extension,
                    content::WebContents& contents) const;
  void OnExtensionUnloaded(content::BrowserContext*, const Extension*,
                           UnloadedExtensionReason) override;

  raw_ptr<content::BrowserContext> context_;
  // This is the only extension quota ledger. Both APIs enter here.
  std::vector<scoped_refptr<PageContextRequest>> requests_;
  base::WeakPtrFactory<HwextApiService> weak_factory_{this};
};

}  // namespace extensions::hwext

namespace extensions {
template <>
struct BrowserContextFactoryDependencies<hwext::HwextApiService> {
  static void DeclareFactoryDependencies(
      BrowserContextKeyedAPIFactory<hwext::HwextApiService>* factory);
};
}  // namespace extensions

#endif
