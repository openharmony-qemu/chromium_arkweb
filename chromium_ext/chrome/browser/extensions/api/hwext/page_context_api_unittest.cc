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

#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/page_context_api.h"

#include "arkweb/chromium_ext/components/hwext/page_context/features.h"
#include "base/test/scoped_feature_list.h"
#include "chrome/browser/extensions/extension_api_unittest.h"

namespace extensions {
namespace {

class PageContextApiTest : public ExtensionApiUnittest {
 public:
  PageContextApiTest() {
    features_.InitAndDisableFeature(::hwext::kPageContext);
  }

 protected:
  std::string Content(const std::string& args) {
    return RunFunctionAndReturnError(
        base::MakeRefCounted<HwextPageContextGetPageContextFunction>(), args);
  }
  std::string Image(const std::string& args) {
    return RunFunctionAndReturnError(
        base::MakeRefCounted<HwextPageContextGetImageDataFunction>(), args);
  }

 private:
  base::test::ScopedFeatureList features_;
};

TEST_F(PageContextApiTest, ContentRejectsMalformedValues) {
  for (const char* args : {
           "[]", "[-1]", "[1.5]", "[\"1\"]", "[true]", "[1,[]]",
           "[1,{},3]",
           "[1,{\"fields\":[]}]", "[1,{\"fields\":[\"unknown\"]}]",
           "[1,{\"fields\":\"innerText\"}]"}) {
    SCOPED_TRACE(args);
    EXPECT_EQ(Content(args), "invalid_argument");
  }
}

TEST_F(PageContextApiTest, ContentDefaultsSubsetAndDuplicatesReachService) {
  // The real disabled service distinguishes accepted input from parser errors.
  for (const char* args : {
           "[1]", "[1,null]", "[1,{}]",
           "[1,{\"fields\":[\"metadata\"]}]",
           "[1,{\"fields\":[\"innerText\",\"innerText\"]}]",
           "[1,{\"fields\":[\"innerText\",\"annotatedPageContent\",\"metadata\"]}]"}) {
    SCOPED_TRACE(args);
    EXPECT_EQ(Content(args), "service_unavailable");
  }
}

TEST_F(PageContextApiTest, ImageRequiresOneKnownType) {
  for (const char* args : {
           "[]", "[1]", "[1,null]", "[1,{}]", "[-1,{\"type\":\"pdf\"}]",
           "[1,{\"type\":\"unknown\"}]", "[1,{\"type\":4}]",
           "[1,{\"type\":\"pdf\"},{}]"}) {
    SCOPED_TRACE(args);
    EXPECT_EQ(Image(args), "invalid_argument");
  }
  EXPECT_EQ(Image("[1,{\"type\":\"screenshot\"}]"), "service_unavailable");
  EXPECT_EQ(Image("[1,{\"type\":\"pdf\"}]"), "service_unavailable");
}

}  // namespace
}  // namespace extensions
