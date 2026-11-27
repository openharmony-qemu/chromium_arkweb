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

#if BUILDFLAG(ARKWEB_EXT_PASSWORD)
// The upstream TU includes this file inside namespace password_manager, so
// close the namespace before including headers and reopen it afterwards.
// Otherwise the included types resolve to password_manager:: prefixed names.
}  // namespace password_manager

#include "cef/libcef/browser/prefs/browser_prefs.h"
#include "chrome/browser/browser_process.h"
#include "components/os_crypt/async/browser/key_provider.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/testing_pref_service.h"
#include "ui/base/unowned_user_data/unowned_user_data_host.h"

// Empty definition so unique_ptr<BackgroundModeManager> in the fake below has
// a complete deleter type. Never instantiated.
class BackgroundModeManager {};

namespace password_manager {

namespace {

// Minimal fake BrowserProcess that only provides local_state().
// Needed because LoginDatabaseSetMigratePasswordsFlagToFile writes the
// migration flag through g_browser_process->local_state().
class FakeBrowserProcessForMigrate : public BrowserProcess {
 public:
  FakeBrowserProcessForMigrate() {
    browser_prefs::RegisterMigratePasswordsPrefs(local_state_.registry());
  }

  FakeBrowserProcessForMigrate(const FakeBrowserProcessForMigrate&) = delete;
  FakeBrowserProcessForMigrate& operator=(
      const FakeBrowserProcessForMigrate&) = delete;

  ~FakeBrowserProcessForMigrate() override = default;

  PrefService* local_state() override { return &local_state_; }

  ui::UnownedUserDataHost& GetUnownedUserDataHost() override {
    return unowned_user_data_host_;
  }
  const ui::UnownedUserDataHost& GetUnownedUserDataHost() const override {
    return unowned_user_data_host_;
  }
  void EndSession() override {}
  void FlushLocalStateAndReply(base::OnceClosure reply) override {
    std::move(reply).Run();
  }
  metrics_services_manager::MetricsServicesManager*
  GetMetricsServicesManager() override {
    return nullptr;
  }
  embedder_support::OriginTrialsSettingsStorage*
  GetOriginTrialsSettingsStorage() override {
    return nullptr;
  }
  metrics::MetricsService* metrics_service() override { return nullptr; }
  ProfileManager* profile_manager() override { return nullptr; }
  scoped_refptr<network::SharedURLLoaderFactory> shared_url_loader_factory()
      override {
    return nullptr;
  }
  signin::ActivePrimaryAccountsMetricsRecorder*
  active_primary_accounts_metrics_recorder() override {
    return nullptr;
  }
  variations::VariationsService* variations_service() override {
    return nullptr;
  }
  BrowserProcessPlatformPart* platform_part() override { return nullptr; }
  NotificationUIManager* notification_ui_manager() override { return nullptr; }
  NotificationPlatformBridge* notification_platform_bridge() override {
    return nullptr;
  }
  SystemNetworkContextManager* system_network_context_manager() override {
    return nullptr;
  }
  network::NetworkQualityTracker* network_quality_tracker() override {
    return nullptr;
  }
  policy::ChromeBrowserPolicyConnector* browser_policy_connector() override {
    return nullptr;
  }
  policy::PolicyService* policy_service() override { return nullptr; }
  IconManager* icon_manager() override { return nullptr; }
  GpuModeManager* gpu_mode_manager() override { return nullptr; }
  void CreateDevToolsProtocolHandler() override {}
  void CreateDevToolsAutoOpener() override {}
  bool IsShuttingDown() override { return false; }
  printing::PrintJobManager* print_job_manager() override { return nullptr; }
  printing::PrintPreviewDialogController* print_preview_dialog_controller()
      override {
    return nullptr;
  }
  printing::BackgroundPrintingManager* background_printing_manager()
      override {
    return nullptr;
  }
  IntranetRedirectDetector* intranet_redirect_detector() override {
    return nullptr;
  }
  const std::string& GetApplicationLocale() override { return empty_locale_; }
  void SetApplicationLocale(const std::string& actual_locale) override {}
  DownloadStatusUpdater* download_status_updater() override { return nullptr; }
  DownloadRequestLimiter* download_request_limiter() override {
    return nullptr;
  }
  BackgroundModeManager* background_mode_manager() override { return nullptr; }
  void set_background_mode_manager_for_test(
      std::unique_ptr<BackgroundModeManager> manager) override {}
  StatusTray* status_tray() override { return nullptr; }
  safe_browsing::SafeBrowsingService* safe_browsing_service() override {
    return nullptr;
  }
  subresource_filter::RulesetService* subresource_filter_ruleset_service()
      override {
    return nullptr;
  }
  StartupData* startup_data() override { return nullptr; }
  component_updater::ComponentUpdateService* component_updater() override {
    return nullptr;
  }
  MediaFileSystemRegistry* media_file_system_registry() override {
    return nullptr;
  }
  WebRtcLogUploader* webrtc_log_uploader() override { return nullptr; }
  network_time::NetworkTimeTracker* network_time_tracker() override {
    return nullptr;
  }
  gcm::GCMDriver* gcm_driver() override { return nullptr; }
  resource_coordinator::TabManager* GetTabManager() override { return nullptr; }
  resource_coordinator::ResourceCoordinatorParts* resource_coordinator_parts()
      override {
    return nullptr;
  }
  SerialPolicyAllowedPorts* serial_policy_allowed_ports() override {
    return nullptr;
  }
  HidSystemTrayIcon* hid_system_tray_icon() override { return nullptr; }
  UsbSystemTrayIcon* usb_system_tray_icon() override { return nullptr; }
  os_crypt_async::OSCryptAsync* os_crypt_async() override { return nullptr; }
  void set_additional_os_crypt_async_provider_for_test(
      size_t precedence,
      std::unique_ptr<os_crypt_async::KeyProvider> provider) override {}
  BuildState* GetBuildState() override { return nullptr; }
  GlobalFeatures* GetFeatures() override { return nullptr; }
  void CreateGlobalFeaturesForTesting() override {}

 private:
  TestingPrefServiceSimple local_state_;
  ui::UnownedUserDataHost unowned_user_data_host_;
  std::string empty_locale_;
};

// Guard that installs a fake g_browser_process for the duration of a test.
class ScopedFakeBrowserProcess {
 public:
  ScopedFakeBrowserProcess()
      : previous_(g_browser_process),
        fake_(std::make_unique<FakeBrowserProcessForMigrate>()) {
    g_browser_process = fake_.get();
  }

  ScopedFakeBrowserProcess(const ScopedFakeBrowserProcess&) = delete;
  ScopedFakeBrowserProcess& operator=(const ScopedFakeBrowserProcess&) = delete;

  ~ScopedFakeBrowserProcess() { g_browser_process = previous_; }

  FakeBrowserProcessForMigrate* fake() { return fake_.get(); }

 private:
  BrowserProcess* previous_;
  std::unique_ptr<FakeBrowserProcessForMigrate> fake_;
};

}  // namespace

TEST_F(LoginDatabaseTest, UpdateLoginDisplayName) {
  PasswordForm form;

  password_manager::PasswordStoreChangeList changes = db().AddLogin(form);
  EXPECT_FALSE(db().UpdateLoginDisplayName(form, nullptr));

  changes = db().AddLogin(form);
  form.url = GURL("http://0.com");
  form.signon_realm = "http://www.example.com/";
  form.action = GURL("http://www.example.com/action");
  form.password_element = u"pwd";
  form.password_value = u"example";
  EXPECT_FALSE(db().UpdateLoginDisplayName(form, &changes));
}

TEST_F(LoginDatabaseTest, UpdateLoginDisplayNameSuccess) {
  PasswordForm form = GenerateExamplePasswordForm();
  form.display_name = u"Original display name";
  ASSERT_EQ(db().AddLogin(form), AddChangeForForm(form));
  form.display_name = u"Updated display name";
  PasswordStoreChangeList changes;

  ASSERT_TRUE(db().UpdateLoginDisplayName(form, &changes));

  ASSERT_EQ(changes.size(), 1u);
  EXPECT_EQ(changes[0].type(), PasswordStoreChange::UPDATE);
  EXPECT_EQ(changes[0].form().display_name, form.display_name);
  EXPECT_TRUE(changes[0].password_changed());

  db_.reset();
  sql::Database verification_db(sql::test::kTestTag);
  ASSERT_TRUE(verification_db.Open(file_));
  sql::Statement statement(
      verification_db.GetUniqueStatement("SELECT display_name FROM logins"));
  ASSERT_TRUE(statement.Step());
  EXPECT_EQ(form.display_name, statement.ColumnString16(0));
  EXPECT_FALSE(statement.Step());
  EXPECT_TRUE(statement.Succeeded());
}

TEST_F(LoginDatabaseTest, UpdateLoginDisplayNameSuccessWithoutChangeList) {
  PasswordForm form = GenerateExamplePasswordForm();
  ASSERT_EQ(db().AddLogin(form), AddChangeForForm(form));
  form.display_name = u"Updated without a change list";

  ASSERT_TRUE(db().UpdateLoginDisplayName(form, nullptr));

  db_.reset();
  sql::Database verification_db(sql::test::kTestTag);
  ASSERT_TRUE(verification_db.Open(file_));
  sql::Statement statement(
      verification_db.GetUniqueStatement("SELECT display_name FROM logins"));
  ASSERT_TRUE(statement.Step());
  EXPECT_EQ(form.display_name, statement.ColumnString16(0));
  EXPECT_FALSE(statement.Step());
  EXPECT_TRUE(statement.Succeeded());
}

// LoginDatabaseSetMigratePasswordsFlagToFile is a free function without a
// header declaration, so redeclare it here to make it callable.
void LoginDatabaseSetMigratePasswordsFlagToFile();

TEST_F(LoginDatabaseTest, MigratePasswordsFlagToFile_NullBrowserProcess) {
  // Unit tests have no browser process installed, so the function should
  // silently skip the pref write without crashing.
  ASSERT_EQ(g_browser_process, nullptr);
  LoginDatabaseSetMigratePasswordsFlagToFile();
  task_environment_.RunUntilIdle();
}

TEST_F(LoginDatabaseTest, MigratePasswordsFlagToFile_SetsPrefAndCommits) {
  ScopedFakeBrowserProcess fake_process;
  PrefService* local_state = fake_process.fake()->local_state();
  ASSERT_NE(local_state, nullptr);
  ASSERT_FALSE(local_state->GetBoolean(
      browser_prefs::kMigratePasswordsToPasswordVault));

  // The test runs on the UI thread, so the call executes synchronously.
  LoginDatabaseSetMigratePasswordsFlagToFile();
  task_environment_.RunUntilIdle();

  EXPECT_TRUE(local_state->GetBoolean(
      browser_prefs::kMigratePasswordsToPasswordVault));
}
#endif
