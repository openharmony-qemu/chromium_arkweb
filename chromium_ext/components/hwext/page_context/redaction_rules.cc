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

#include "arkweb/chromium_ext/components/hwext/page_context/redaction_rules.h"

#include "base/strings/string_split.h"
#include "base/strings/string_util.h"

namespace hwext::page_context {
namespace {

constexpr RedactionRule kRules[] = {
    {RuleAttribute::kType, RuleMatch::kEquals, "password"},
    {RuleAttribute::kAutocompleteToken, RuleMatch::kPrefix, "cc-"},
};

bool Matches(std::string_view value, const RedactionRule& rule) {
  return rule.match == RuleMatch::kEquals
             ? base::EqualsCaseInsensitiveASCII(value, rule.pattern)
             : base::StartsWith(value, rule.pattern,
                                base::CompareCase::INSENSITIVE_ASCII);
}

}  // namespace

base::span<const RedactionRule> GetPageRedactionRules() {
  return kRules;
}

bool IsSensitive(const SensitiveFacts& facts,
                 base::span<const RedactionRule> rules) {
  if (facts.was_password || facts.autofill_payment) {
    return true;
  }
  for (const auto& rule : rules) {
    if (rule.attribute == RuleAttribute::kType && Matches(facts.type, rule)) {
      return true;
    }
    if (rule.attribute != RuleAttribute::kAutocompleteToken) {
      continue;
    }
    for (std::string_view token : base::SplitStringPiece(
             facts.autocomplete, base::kWhitespaceASCII, base::KEEP_WHITESPACE,
             base::SPLIT_WANT_NONEMPTY)) {
      if (Matches(token, rule)) {
        return true;
      }
    }
  }
  return false;
}

}  // namespace hwext::page_context
