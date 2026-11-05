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

#ifndef ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_PAGE_CONTEXT_API_H_
#define ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_PAGE_CONTEXT_API_H_

#include "base/memory/weak_ptr.h"
#include "extensions/browser/extension_function.h"

namespace extensions::hwext {
class PageContextRequest;
}

namespace extensions {

class HwextPageContextGetPageContextFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("hwext.pageContext.getPageContext",
                             HWEXT_PAGECONTEXT_GETPAGECONTEXT)

 protected:
  ~HwextPageContextGetPageContextFunction() override = default;
  ResponseAction Run() override;
  void OnBrowserContextShutdown() override;

 private:
  base::WeakPtr<hwext::PageContextRequest> request_;
};

class HwextPageContextGetImageDataFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("hwext.pageContext.getImageData",
                             HWEXT_PAGECONTEXT_GETIMAGEDATA)

 protected:
  ~HwextPageContextGetImageDataFunction() override = default;
  ResponseAction Run() override;
  void OnBrowserContextShutdown() override;

 private:
  base::WeakPtr<hwext::PageContextRequest> request_;
};

}  // namespace extensions

#endif  // ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_PAGE_CONTEXT_API_H_
