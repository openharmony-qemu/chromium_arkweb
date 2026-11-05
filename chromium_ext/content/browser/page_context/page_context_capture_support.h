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

#ifndef ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_PAGE_CONTEXT_PAGE_CONTEXT_CAPTURE_SUPPORT_H_
#define ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_PAGE_CONTEXT_PAGE_CONTEXT_CAPTURE_SUPPORT_H_

#include "content/common/content_export.h"
#include "third_party/blink/public/common/tokens/tokens.h"

namespace content {
class RenderFrameHost;
CONTENT_EXPORT blink::DocumentToken GetPageContextDocumentToken(
    RenderFrameHost& frame);
}  // namespace content

#endif
