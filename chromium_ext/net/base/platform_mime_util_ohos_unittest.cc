/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <string>
#include <unordered_set>

#include "arkweb/build/features/features.h"
#include "arkweb/ohos_adapter_ndk/interfaces/mock/mock_ohos_adapter_helper.h"
#include "testing/gtest/include/gtest/gtest.h"

#define protected public
#include "net/base/platform_mime_util.h"
#undef protected

#if BUILDFLAG(ARKWEB_UTD_MIME_FALLBACK) && BUILDFLAG(ARKWEB_TEST)
#include "arkweb/ohos_adapter_ndk/interfaces/utd_mime_adapter.h"
#include "testing/gmock/include/gmock/gmock.h"
#endif

#if BUILDFLAG(ARKWEB_UTD_MIME_FALLBACK) && BUILDFLAG(ARKWEB_TEST)
using ::testing::_;
using ::testing::Return;
using ::testing::ReturnRef;

namespace OHOS::NWeb {

// gmock implementation of UtdMimeAdapter for testing the forwarding layer.
class MockUtdMimeAdapter : public UtdMimeAdapter {
 public:
  MOCK_METHOD(bool,
              GetMimeTypeFromExtension,
              (std::string_view extension, std::string* result),
              (override));
  MOCK_METHOD(bool,
              GetPreferredExtensionForMimeType,
              (std::string_view mime_type, base::FilePath::StringType* ext),
              (override));
  MOCK_METHOD(bool,
              GetExtensionsForMimeType,
              (std::string_view mime_type,
               std::unordered_set<base::FilePath::StringType>* extensions),
              (override));
};

}  // namespace OHOS::NWeb
#endif  // BUILDFLAG(ARKWEB_UTD_MIME_FALLBACK) && BUILDFLAG(ARKWEB_TEST)

namespace net {

// ---------------------------------------------------------------------------
// GetPlatformMimeTypeFromExtension (xdg static table, no UTD, no mock needed).
// These tests run unconditionally.
// ---------------------------------------------------------------------------

TEST(PlatformMimeUtilOhosTest, GetPlatformMimeTypeFromExtension_Html) {
  PlatformMimeUtil util;
  std::string result;
  EXPECT_TRUE(util.GetPlatformMimeTypeFromExtension("html", &result));
  EXPECT_EQ(result, "text/html");
}

TEST(PlatformMimeUtilOhosTest, GetPlatformMimeTypeFromExtension_Unknown) {
  PlatformMimeUtil util;
  std::string result;
  EXPECT_FALSE(util.GetPlatformMimeTypeFromExtension("xyzqwerty", &result));
}

#if BUILDFLAG(ARKWEB_UTD_MIME_FALLBACK) && BUILDFLAG(ARKWEB_TEST)
// ---------------------------------------------------------------------------
// UTD forwarding tests (require SetInstance mock injection, only available
// when ARKWEB_TEST is enabled).
// ---------------------------------------------------------------------------

class PlatformMimeUtilOhosUtdTest : public ::testing::Test {
 protected:
  void SetUp() override {
    instance_ = std::make_unique<OHOS::NWeb::MockOhosAdapterHelper>();
    OHOS::NWeb::OhosAdapterHelper::SetInstance(instance_.get());
    EXPECT_CALL(*instance_, GetUtdMimeAdapterInstance())
        .WillRepeatedly(ReturnRef(mock_utd_));
  }

  void TearDown() override {
    testing::Mock::VerifyAndClearExpectations(instance_.get());
    OHOS::NWeb::OhosAdapterHelper::SetInstance(nullptr);
    instance_.reset();
  }

  PlatformMimeUtil util_;
  OHOS::NWeb::MockUtdMimeAdapter mock_utd_;
  std::unique_ptr<OHOS::NWeb::MockOhosAdapterHelper> instance_;
};

// GetUtdMimeTypeFromExtension (forwards to UtdMimeAdapter).

TEST_F(PlatformMimeUtilOhosUtdTest, GetUtdMimeTypeFromExtension_ForwardsTrue) {
  EXPECT_CALL(mock_utd_, GetMimeTypeFromExtension("html", _))
      .WillOnce([](std::string_view, std::string* result) {
        *result = "text/html";
        return true;
      });
  std::string result;
  EXPECT_TRUE(util_.GetUtdMimeTypeFromExtension("html", &result));
  EXPECT_EQ(result, "text/html");
}

TEST_F(PlatformMimeUtilOhosUtdTest, GetUtdMimeTypeFromExtension_ForwardsFalse) {
  EXPECT_CALL(mock_utd_, GetMimeTypeFromExtension("xyz", _))
      .WillOnce(Return(false));
  std::string result;
  EXPECT_FALSE(util_.GetUtdMimeTypeFromExtension("xyz", &result));
}

// GetPlatformPreferredExtensionForMimeType (forwards to UtdMimeAdapter).

TEST_F(PlatformMimeUtilOhosUtdTest,
       GetPlatformPreferredExtension_ForwardsTrue) {
  EXPECT_CALL(mock_utd_, GetPreferredExtensionForMimeType("image/jpeg", _))
      .WillOnce([](std::string_view, base::FilePath::StringType* ext) {
        *ext = "jpg";
        return true;
      });
  base::FilePath::StringType ext;
  EXPECT_TRUE(
      util_.GetPlatformPreferredExtensionForMimeType("image/jpeg", &ext));
  EXPECT_EQ(ext, "jpg");
}

TEST_F(PlatformMimeUtilOhosUtdTest,
       GetPlatformPreferredExtension_ForwardsFalse) {
  EXPECT_CALL(mock_utd_, GetPreferredExtensionForMimeType("foo/bar", _))
      .WillOnce(Return(false));
  base::FilePath::StringType ext;
  EXPECT_FALSE(util_.GetPlatformPreferredExtensionForMimeType("foo/bar", &ext));
}

// GetPlatformExtensionsForMimeType (forwards to UtdMimeAdapter, void return).

TEST_F(PlatformMimeUtilOhosUtdTest, GetPlatformExtensionsForMimeType_Forwards) {
  EXPECT_CALL(mock_utd_, GetExtensionsForMimeType("image/jpeg", _))
      .WillOnce([](std::string_view,
                   std::unordered_set<base::FilePath::StringType>* exts) {
        exts->insert("jpg");
        exts->insert("jpeg");
        return true;
      });
  std::unordered_set<base::FilePath::StringType> exts;
  util_.GetPlatformExtensionsForMimeType("image/jpeg", &exts);
  EXPECT_EQ(exts.size(), 2u);
  EXPECT_TRUE(exts.count("jpg"));
  EXPECT_TRUE(exts.count("jpeg"));
}
#endif  // BUILDFLAG(ARKWEB_UTD_MIME_FALLBACK) && BUILDFLAG(ARKWEB_TEST)

}  // namespace net
