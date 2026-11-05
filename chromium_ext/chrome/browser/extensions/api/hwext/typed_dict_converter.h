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

#ifndef ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_TYPED_DICT_CONVERTER_H_
#define ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_TYPED_DICT_CONVERTER_H_

#include "base/types/expected.h"
#include "arkweb/chromium_ext/chrome/common/extensions/api/hwext_page_context.h"
#include "arkweb/chromium_ext/components/optimization_guide/content/browser/page_context_collection.h"

namespace extensions::hwext {

base::expected<api::hwext_page_context::PageContextResult,
               api::hwext_page_context::PageContextErrorCode>
ToTypedPageContext(::hwext::page_context::CollectedPageContext collected,
                   int tab_id,
                   const std::string& document_id,
                   const std::string& origin,
                   double captured_at);

}  // namespace extensions::hwext

#endif  // ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_TYPED_DICT_CONVERTER_H_
