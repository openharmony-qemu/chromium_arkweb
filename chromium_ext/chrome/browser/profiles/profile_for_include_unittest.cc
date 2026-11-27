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

#include "arkweb/build/features/features.h"
#include "build/buildflag.h"

#if BUILDFLAG(ARKWEB_ARKWEB_EXTENSIONS)

#include <string>
#include <vector>

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/test/scoped_command_line.h"
#include "base/test/task_environment.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/test/browser_task_environment.h"
#include "content/public/browser/zoom_level_delegate.h"
#include "content/public/common/content_switches.h"
#include "testing/gtest/include/gtest/gtest.h"

// The code under test lives in
// arkweb/chromium_ext/chrome/browser/profiles/profile_for_include.cc, which is
// #included by chrome/browser/profiles/profile.cc and therefore already part of
// //chrome/browser/profiles. Including it here as well would duplicate the
// Profile::HasOTRProfile/GetOTRProfile/SetHasIncognitoNWebCallback symbols at
// link time, so this test links against the library instead.

namespace {

// Minimal concrete Profile. Only the members exercised by
// profile_for_include.cc carry state; every pure virtual is a stub.
class FakeProfile : public Profile {
 public:
  explicit FakeProfile(Profile* original) : Profile(nullptr), original_(original) {}
  ~FakeProfile() override {
    // BrowserContextImpl's destructor hits NOTREACHED() unless shutdown was
    // announced first. NotifyWillBeDestroyed() alone is sufficient here: no
    // storage partitions are ever created for this fake, so
    // ShutdownStoragePartitions(), which routes deletion through
    // content::BrowserTaskExecutor (uninitialized in these tests), must not
    // be called.
    NotifyWillBeDestroyed();
  }

  using Profile::NotifyOffTheRecordProfileCreated;
  using Profile::ClearOffTheRecordProfile;

  // content::BrowserContext pure virtuals.
  base::FilePath GetPath() const override { return base::FilePath(); }
  content::DownloadManagerDelegate* GetDownloadManagerDelegate() override {
    return nullptr;
  }
  content::BrowserPluginGuestManager* GetGuestManager() override {
    return nullptr;
  }
  storage::SpecialStoragePolicy* GetSpecialStoragePolicy() override {
    return nullptr;
  }
  content::PlatformNotificationService* GetPlatformNotificationService()
      override {
    return nullptr;
  }
  content::PushMessagingService* GetPushMessagingService() override {
    return nullptr;
  }
  content::StorageNotificationService* GetStorageNotificationService()
      override {
    return nullptr;
  }
  content::SSLHostStateDelegate* GetSSLHostStateDelegate() override {
    return nullptr;
  }
  content::PermissionControllerDelegate* GetPermissionControllerDelegate()
      override {
    return nullptr;
  }
  content::ClientHintsControllerDelegate* GetClientHintsControllerDelegate()
      override {
    return nullptr;
  }
  content::BackgroundFetchDelegate* GetBackgroundFetchDelegate() override {
    return nullptr;
  }
  content::BackgroundSyncController* GetBackgroundSyncController() override {
    return nullptr;
  }
  content::BrowsingDataRemoverDelegate* GetBrowsingDataRemoverDelegate()
      override {
    return nullptr;
  }
  std::unique_ptr<content::ZoomLevelDelegate> CreateZoomLevelDelegate(
      const base::FilePath& partition_path) override {
    return nullptr;
  }
  content::ReduceAcceptLanguageControllerDelegate*
  GetReduceAcceptLanguageControllerDelegate() override {
    return nullptr;
  }

  // Profile pure virtuals.
  base::Time GetCreationTime() const override { return base::Time(); }
  scoped_refptr<base::SequencedTaskRunner> GetIOTaskRunner() override {
    return nullptr;
  }
  std::string GetProfileUserName() const override { return std::string(); }
  std::vector<Profile*> GetAllOffTheRecordProfiles() override { return {}; }
  void DestroyOffTheRecordProfile(Profile* otr_profile) override {}
  bool HasOffTheRecordProfile(const OTRProfileID& otr_profile_id) override {
    return false;
  }
  bool HasAnyOffTheRecordProfile() override { return false; }
  Profile* GetOffTheRecordProfile(const OTRProfileID& otr_profile_id,
                                  bool create_if_needed) override {
    return nullptr;
  }
  ExtensionSpecialStoragePolicy* GetExtensionSpecialStoragePolicy() override {
    return nullptr;
  }
  scoped_refptr<network::SharedURLLoaderFactory> GetURLLoaderFactory()
      override {
    return nullptr;
  }
  Profile* GetOriginalProfile() override { return original_; }
  const Profile* GetOriginalProfile() const override { return original_; }
  bool IsChild() const override { return false; }
  PrefService* GetPrefs() override { return nullptr; }
  const PrefService* GetPrefs() const override { return nullptr; }
  bool IsSameOrParent(Profile* profile) override { return this == profile; }
  base::Time GetStartTime() const override { return base::Time(); }
  ProfileKey* GetProfileKey() const override { return nullptr; }
  policy::SchemaRegistryService* GetPolicySchemaRegistryService() override {
    return nullptr;
  }
  policy::UserCloudPolicyManager* GetUserCloudPolicyManager() override {
    return nullptr;
  }
  policy::ProfileCloudPolicyManager* GetProfileCloudPolicyManager() override {
    return nullptr;
  }
  policy::CloudPolicyManager* GetCloudPolicyManager() override {
    return nullptr;
  }
  policy::ProfilePolicyConnector* GetProfilePolicyConnector() override {
    return nullptr;
  }
  const policy::ProfilePolicyConnector* GetProfilePolicyConnector()
      const override {
    return nullptr;
  }
  base::FilePath last_selected_directory() override {
    return base::FilePath();
  }
  void set_last_selected_directory(const base::FilePath& path) override {}
  GURL GetHomePage() override { return GURL(); }
  bool WasCreatedByVersionOrLater(const std::string& version) override {
    return false;
  }
  bool IsNewProfile() const override { return false; }
  void SetCreationTimeForTesting(base::Time creation_time) override {}
  void RecordPrimaryMainFrameNavigation() override {}

 protected:
  bool IsSignedIn() override { return false; }

 private:
  raw_ptr<Profile> original_ = nullptr;
};

class ProfileForIncludeUnitTest : public testing::Test {
 public:
  void SetUp() override {
    static bool initialized = false;
    if (!initialized) {
      int argc = 1;
      const char* argv[] = {"test_program"};
      base::CommandLine::Init(argc, argv);
      initialized = true;
    }
    command_line_.GetProcessCommandLine()->RemoveSwitch(
        switches::kEnableNwebEx);
    // Clean up any callback registered by an earlier test.
    Profile::SetHasIncognitoNWebCallback(
        Profile::HasIncognitoNWebCallback());
  }

  void TearDown() override {
    Profile::SetHasIncognitoNWebCallback(
        Profile::HasIncognitoNWebCallback());
  }

  // Destroying a BrowserContext tears down BrowserContextImpl members through
  // content::BrowserTaskExecutor, which only exists when the content test task
  // environment is used (a plain base::test::TaskEnvironment leaves the
  // executor null and crashes on destruction).
  content::BrowserTaskEnvironment task_environment_;
  base::test::ScopedCommandLine command_line_;
};

// Coverage-instrumented builds normally flush the LLVM counters from an atexit
// handler in the profile runtime, but the test process exit path used here does
// not run it. The last test in this file therefore dumps the profile itself.
// The weak symbol is null in non-instrumented builds, making this a no-op.
extern "C" __attribute__((weak)) int __llvm_profile_write_file(void);

TEST_F(ProfileForIncludeUnitTest, GetOTRProfileWithoutSwitch) {
  FakeProfile original(nullptr);
  FakeProfile otr(&original);
  original.NotifyOffTheRecordProfileCreated(&otr);

  EXPECT_EQ(original.GetOTRProfile(), nullptr);
}

TEST_F(ProfileForIncludeUnitTest, GetOTRProfileWithSwitch) {
  FakeProfile original(nullptr);
  FakeProfile otr(&original);
  original.NotifyOffTheRecordProfileCreated(&otr);
  command_line_.GetProcessCommandLine()->AppendSwitch(
      switches::kEnableNwebEx);

  EXPECT_EQ(original.GetOTRProfile(), &otr);
}

TEST_F(ProfileForIncludeUnitTest, HasOTRProfileWithoutSwitch) {
  FakeProfile original(nullptr);
  FakeProfile otr(&original);
  original.NotifyOffTheRecordProfileCreated(&otr);
  Profile::SetHasIncognitoNWebCallback(
      base::BindRepeating([] { return true; }));

  EXPECT_FALSE(original.HasOTRProfile());
}

TEST_F(ProfileForIncludeUnitTest, HasOTRProfileWithoutOtrProfile) {
  command_line_.GetProcessCommandLine()->AppendSwitch(
      switches::kEnableNwebEx);
  FakeProfile original(nullptr);

  // off_the_record_ is unset, so the OTR state must report false regardless of
  // the callback.
  Profile::SetHasIncognitoNWebCallback(
      base::BindRepeating([] { return true; }));
  EXPECT_FALSE(original.HasOTRProfile());
}

TEST_F(ProfileForIncludeUnitTest, HasOTRProfileWithoutCallback) {
  command_line_.GetProcessCommandLine()->AppendSwitch(
      switches::kEnableNwebEx);
  FakeProfile original(nullptr);
  FakeProfile otr(&original);
  original.NotifyOffTheRecordProfileCreated(&otr);
  // No callback registered: the state must fall back to false.

  EXPECT_FALSE(original.HasOTRProfile());
}

TEST_F(ProfileForIncludeUnitTest, HasOTRProfileWithCallback) {
  command_line_.GetProcessCommandLine()->AppendSwitch(
      switches::kEnableNwebEx);
  FakeProfile original(nullptr);
  FakeProfile otr(&original);
  original.NotifyOffTheRecordProfileCreated(&otr);

  Profile::SetHasIncognitoNWebCallback(
      base::BindRepeating([] { return true; }));
  EXPECT_TRUE(original.HasOTRProfile());

  Profile::SetHasIncognitoNWebCallback(
      base::BindRepeating([] { return false; }));
  EXPECT_FALSE(original.HasOTRProfile());
}

TEST_F(ProfileForIncludeUnitTest, ClearOffTheRecordProfile) {
  command_line_.GetProcessCommandLine()->AppendSwitch(
      switches::kEnableNwebEx);
  FakeProfile original(nullptr);
  FakeProfile otr(&original);
  original.NotifyOffTheRecordProfileCreated(&otr);
  Profile::SetHasIncognitoNWebCallback(
      base::BindRepeating([] { return true; }));
  EXPECT_TRUE(original.HasOTRProfile());

  original.ClearOffTheRecordProfile(&otr);
  EXPECT_EQ(original.GetOTRProfile(), nullptr);
  EXPECT_FALSE(original.HasOTRProfile());
    if (__llvm_profile_write_file) {
      __llvm_profile_write_file();
    }
}

// Coverage-instrumented builds normally flush the LLVM counters from an
// atexit handler in the profile runtime, but the test process exit path
// does not run it. A global test environment dumps the whole accumulated
// counter state once every test has finished, regardless of the order in
// which the suites run.
namespace {
class CoverageFlushEnvironment : public testing::Environment {
 public:
  void TearDown() override {
    if (__llvm_profile_write_file) {
      __llvm_profile_write_file();
    }
  }
};

// Static initialization runs before main(), so the environment is
// registered before RUN_ALL_TESTS() and TearDown() runs after every test.
const bool kCoverageFlushRegistered = [] {
  testing::AddGlobalTestEnvironment(new CoverageFlushEnvironment);
  return true;
}();
}  // namespace

}  // namespace
#endif
