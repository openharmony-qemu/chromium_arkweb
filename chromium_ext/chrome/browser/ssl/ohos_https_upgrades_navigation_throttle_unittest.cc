/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#include "chrome/browser/ssl/ohos_https_upgrades_navigation_throttle.h"

#include "content/public/test/mock_navigation_handle.h"
#include "content/public/test/mock_navigation_throttle_registry.h"
#include "gtest/gtest.h"
#include "url/gurl.h"

class OhosHttpsUpgradesNavigationThrottleTest : public ::testing::Test {
 protected:
  // MaybeCreateAndAdd() bails out before touching the WebContents for every
  // case exercised below, so a handle without a RenderFrameHost is enough.
  content::MockNavigationHandle handle_;
};

// Non-HTTP(S) schemes are never upgraded.
TEST_F(OhosHttpsUpgradesNavigationThrottleTest,
       MaybeCreateAndAdd_NonHttpScheme) {
  handle_.set_url(GURL("ftp://example.com"));
  content::MockNavigationThrottleRegistry registry(&handle_);

  OhosHttpsUpgradesNavigationThrottle::MaybeCreateAndAdd(registry);

  EXPECT_TRUE(registry.throttles().empty());
}

// Only primary main-frame navigations are upgraded.
TEST_F(OhosHttpsUpgradesNavigationThrottleTest,
       MaybeCreateAndAdd_NotPrimaryMainFrame) {
  handle_.set_url(GURL("http://example.com"));
  handle_.set_is_in_primary_main_frame(false);
  content::MockNavigationThrottleRegistry registry(&handle_);

  OhosHttpsUpgradesNavigationThrottle::MaybeCreateAndAdd(registry);

  EXPECT_TRUE(registry.throttles().empty());
}

// Same-document navigations are never upgraded.
TEST_F(OhosHttpsUpgradesNavigationThrottleTest,
       MaybeCreateAndAdd_SameDocument) {
  handle_.set_url(GURL("http://example.com"));
  handle_.set_is_in_primary_main_frame(true);
  handle_.set_is_same_document(true);
  content::MockNavigationThrottleRegistry registry(&handle_);

  OhosHttpsUpgradesNavigationThrottle::MaybeCreateAndAdd(registry);

  EXPECT_TRUE(registry.throttles().empty());
}

// Without a WebContents there is no OhosHttpsUpgradesHelper, so the throttle
// is not added even when the navigation itself is eligible.
TEST_F(OhosHttpsUpgradesNavigationThrottleTest,
       MaybeCreateAndAdd_NoWebContents) {
  handle_.set_url(GURL("https://example.com"));
  handle_.set_is_in_primary_main_frame(true);
  handle_.set_is_same_document(false);
  content::MockNavigationThrottleRegistry registry(&handle_);

  OhosHttpsUpgradesNavigationThrottle::MaybeCreateAndAdd(registry);

  EXPECT_TRUE(registry.throttles().empty());
}

// The throttle reports a stable name for logging.
TEST_F(OhosHttpsUpgradesNavigationThrottleTest, GetNameForLogging) {
  content::MockNavigationThrottleRegistry registry(&handle_);
  OhosHttpsUpgradesNavigationThrottle throttle(registry);

  EXPECT_STREQ(throttle.GetNameForLogging(),
               "OhosHttpsUpgradesNavigationThrottle");
}
