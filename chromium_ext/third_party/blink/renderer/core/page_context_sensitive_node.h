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

#ifndef ARKWEB_CHROMIUM_EXT_THIRD_PARTY_BLINK_RENDERER_CORE_PAGE_CONTEXT_SENSITIVE_NODE_H_
#define ARKWEB_CHROMIUM_EXT_THIRD_PARTY_BLINK_RENDERER_CORE_PAGE_CONTEXT_SENSITIVE_NODE_H_


#include "base/containers/span.h"
#include "third_party/blink/renderer/core/core_export.h"

namespace blink {
class Document;
class Element;
class Node;

CORE_EXPORT bool IsPageContextSensitive(const Element& element);
CORE_EXPORT bool IsPageContextSensitiveNode(const Node& node);
CORE_EXPORT void SetPageContextPaymentFields(Document&, base::span<const int32_t>);
}  // namespace blink

#endif  // ARKWEB_CHROMIUM_EXT_THIRD_PARTY_BLINK_RENDERER_CORE_PAGE_CONTEXT_SENSITIVE_NODE_H_
