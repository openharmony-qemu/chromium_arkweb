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

#include "testing/gtest/include/gtest/gtest.h"

namespace hwext::page_context {

TEST(PageRedactionRulesTest, PasswordAndAutocompleteTokens) {
  EXPECT_TRUE(IsSensitive({.type = "PASSWORD"}));
  EXPECT_TRUE(IsSensitive({.type = "text", .was_password = true}));
  EXPECT_TRUE(IsSensitive({.autofill_payment = true}));
  EXPECT_TRUE(IsSensitive({.autocomplete = "section-checkout\tCC-NUMBER"}));
  EXPECT_TRUE(IsSensitive({.autocomplete = "shipping\ncc-exp-month"}));
  EXPECT_TRUE(IsSensitive({.autocomplete = "\vsection-checkout\fcc-number\r"}));
  EXPECT_FALSE(IsSensitive({.autocomplete = "not-cc-number email"}));
  EXPECT_FALSE(IsSensitive({.type = "text", .autocomplete = "name"}));
  EXPECT_FALSE(IsSensitive({.autocomplete = " \t\r\n"}));
}

TEST(PageRedactionRulesTest, NewRuleDoesNotChangeCollector) {
  const RedactionRule rules[] = {
      {RuleAttribute::kAutocompleteToken, RuleMatch::kEquals, "one-time-code"}};
  EXPECT_TRUE(IsSensitive({.autocomplete = "section-login one-time-code"}, rules));
  EXPECT_FALSE(IsSensitive({.autocomplete = "one-time-code-extra"}, rules));
}

TEST(PageRedactionRulesTest, ConfiguredRulesUseOnlyTheirOwnAttribute) {
  const RedactionRule rules[] = {
      {RuleAttribute::kType, RuleMatch::kPrefix, "private-"}};
  EXPECT_TRUE(IsSensitive({.type = "PRIVATE-code"}, rules));
  EXPECT_FALSE(IsSensitive({.autocomplete = "private-code"}, rules));
  EXPECT_FALSE(IsSensitive({.type = "ordinary"}, rules));
}

}  // namespace hwext::page_context
