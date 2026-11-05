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

#ifndef ARKWEB_CHROMIUM_EXT_COMPONENTS_HWEXT_PAGE_CONTEXT_REDACTION_RULES_H_
#define ARKWEB_CHROMIUM_EXT_COMPONENTS_HWEXT_PAGE_CONTEXT_REDACTION_RULES_H_

#include <string_view>

#include "base/containers/span.h"

namespace hwext::page_context {

struct SensitiveFacts {
  std::string_view type;
  std::string_view autocomplete;
  bool was_password = false;
  bool autofill_payment = false;
};

enum class RuleAttribute { kType, kAutocompleteToken };
enum class RuleMatch { kEquals, kPrefix };
struct RedactionRule {
  RuleAttribute attribute;
  RuleMatch match;
  std::string_view pattern;
};

base::span<const RedactionRule> GetPageRedactionRules();
bool IsSensitive(const SensitiveFacts& facts,
                 base::span<const RedactionRule> rules = GetPageRedactionRules());

}  // namespace hwext::page_context

#endif  // ARKWEB_CHROMIUM_EXT_COMPONENTS_HWEXT_PAGE_CONTEXT_REDACTION_RULES_H_
