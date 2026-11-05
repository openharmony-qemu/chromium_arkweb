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

#ifndef ARKWEB_CHROMIUM_EXT_THIRD_PARTY_BLINK_RENDERER_MODULES_CONTENT_EXTRACTION_PAGE_CONTEXT_COLLECTION_H_
#define ARKWEB_CHROMIUM_EXT_THIRD_PARTY_BLINK_RENDERER_MODULES_CONTENT_EXTRACTION_PAGE_CONTEXT_COLLECTION_H_

#include "arkweb/chromium_ext/third_party/blink/public/mojom/content_extraction/page_context.mojom-blink.h"
#include "third_party/blink/public/mojom/content_extraction/ai_page_content.mojom-blink.h"

namespace blink {
class LayoutEmbeddedContent;
class LocalFrame;
class LayoutObject;

bool PreparePageContextFrame(LocalFrame&,
                             const mojom::blink::PageContextRequest&);
const LayoutEmbeddedContent* GetPageContextChildFrame(const LayoutObject&);
bool IsPageContextSemanticElement(const LayoutObject&);
void ProtectPageContextAttributes(const LayoutObject&,
                                  mojom::blink::AIPageContentAttributes&);
bool PageContextSkipsDescendants(const LayoutObject&, bool native_skip);

}  // namespace blink

#endif  // ARKWEB_CHROMIUM_EXT_THIRD_PARTY_BLINK_RENDERER_MODULES_CONTENT_EXTRACTION_PAGE_CONTEXT_COLLECTION_H_
