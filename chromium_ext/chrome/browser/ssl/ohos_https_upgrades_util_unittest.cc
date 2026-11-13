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

#include "arkweb/build/features/features.h"

#if BUILDFLAG(IS_ARKWEB_EXT)
#include "arkweb/ohos_nweb_ex/build/features/features.h"
#endif

#include <gtest/gtest.h>

#include "arkweb/chromium_ext/chrome/browser/ssl/ohos_https_upgrades_util.h"

class OhosHttpsUpgradesUtilTest : public testing::Test {
 protected:
  void SetUp() override {
    // The flag is a process-wide static; reset it so the tests below do not
    // depend on the order they run in.
    OhosHttpsUpgradesUtil::EnableHttpsUpgrades(false);
  }

  void TearDown() override {
    OhosHttpsUpgradesUtil::EnableHttpsUpgrades(false);
  }
};

// The flag defaults to disabled.
TEST_F(OhosHttpsUpgradesUtilTest, DefaultIsDisabled) {
  EXPECT_FALSE(OhosHttpsUpgradesUtil::IsHttpsUpgradeEnabled());
}

// Enabling flips the flag and IsHttpsUpgradeEnabled() observes it.
TEST_F(OhosHttpsUpgradesUtilTest, EnableThenQuery) {
  OhosHttpsUpgradesUtil::EnableHttpsUpgrades(true);
  EXPECT_TRUE(OhosHttpsUpgradesUtil::IsHttpsUpgradeEnabled());
}

// Enabling twice takes the early-return path the second time and keeps the
// flag enabled.
TEST_F(OhosHttpsUpgradesUtilTest, EnableTwiceKeepsEnabled) {
  OhosHttpsUpgradesUtil::EnableHttpsUpgrades(true);
  OhosHttpsUpgradesUtil::EnableHttpsUpgrades(true);
  EXPECT_TRUE(OhosHttpsUpgradesUtil::IsHttpsUpgradeEnabled());
}

// Disabling after enabling flips the flag back.
TEST_F(OhosHttpsUpgradesUtilTest, DisableAfterEnable) {
  OhosHttpsUpgradesUtil::EnableHttpsUpgrades(true);
  OhosHttpsUpgradesUtil::EnableHttpsUpgrades(false);
  EXPECT_FALSE(OhosHttpsUpgradesUtil::IsHttpsUpgradeEnabled());
}

// Disabling when already disabled takes the early-return path.
TEST_F(OhosHttpsUpgradesUtilTest, DisableTwiceIsNoOp) {
  OhosHttpsUpgradesUtil::EnableHttpsUpgrades(false);
  OhosHttpsUpgradesUtil::EnableHttpsUpgrades(false);
  EXPECT_FALSE(OhosHttpsUpgradesUtil::IsHttpsUpgradeEnabled());
}
