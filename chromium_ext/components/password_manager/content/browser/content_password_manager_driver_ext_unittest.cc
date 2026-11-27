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

#include "arkweb/chromium_ext/components/password_manager/content/browser/content_password_manager_driver_ext.h"
#include "components/password_manager/core/browser/stub_password_manager_client.h"

namespace password_manager {

namespace {

// Client that records the ext autofill callbacks. The two base classes
// are siblings that each derive from PasswordManagerClient, so the
// joined class must override every pure virtual itself and forward to
// the Stub implementation to become the unique final overrider.
class RecordingPasswordManagerClient final
    : public StubPasswordManagerClient,
      public PasswordManagerClientExt {
 public:
  RecordingPasswordManagerClient() = default;
  RecordingPasswordManagerClient(const RecordingPasswordManagerClient&) =
      delete;
  RecordingPasswordManagerClient& operator=(
      const RecordingPasswordManagerClient&) = delete;
  ~RecordingPasswordManagerClient() override = default;

  PasswordManagerClientExt* AsPasswordManagerClientExt() override {
    return this;
  }

  // The driver takes a PasswordManagerClient pointer, and this class
  // has two client base subobjects, so callers must downcast first.
  StubPasswordManagerClient* AsStubClient() {
    return static_cast<StubPasswordManagerClient*>(this);
  }

  PasswordChangeServiceInterface* GetPasswordChangeService()
      const override {
    return StubPasswordManagerClient::GetPasswordChangeService();
  }
  const GURL& GetLastCommittedURL() const override {
    return StubPasswordManagerClient::GetLastCommittedURL();
  }
  url::Origin GetLastCommittedOrigin() const override {
    return StubPasswordManagerClient::GetLastCommittedOrigin();
  }
  const CredentialsFilter* GetStoreResultFilter() const override {
    return StubPasswordManagerClient::GetStoreResultFilter();
  }

  safe_browsing::PasswordProtectionService*
  GetPasswordProtectionService() const override {
    return StubPasswordManagerClient::GetPasswordProtectionService();
  }
  void CheckSafeBrowsingReputation(const GURL& form_action,
                                   const GURL& frame_url) override {
    StubPasswordManagerClient::CheckSafeBrowsingReputation(form_action,
                                                           frame_url);
  }
  ukm::SourceId GetUkmSourceId() override {
    return StubPasswordManagerClient::GetUkmSourceId();
  }
  PasswordManagerMetricsRecorder* GetMetricsRecorder() override {
    return StubPasswordManagerClient::GetMetricsRecorder();
  }
  signin::IdentityManager* GetIdentityManager() override {
    return StubPasswordManagerClient::GetIdentityManager();
  }
  const signin::IdentityManager* GetIdentityManager() const override {
    return StubPasswordManagerClient::GetIdentityManager();
  }
  scoped_refptr<network::SharedURLLoaderFactory> GetURLLoaderFactory()
      override {
    return StubPasswordManagerClient::GetURLLoaderFactory();
  }
  bool IsIsolationForPasswordSitesEnabled() const override {
    return StubPasswordManagerClient::IsIsolationForPasswordSitesEnabled();
  }
  bool IsNewTabPage() const override {
    return StubPasswordManagerClient::IsNewTabPage();
  }
  void OpenPasswordDetailsBubble(
      const password_manager::PasswordForm& form) override {
    StubPasswordManagerClient::OpenPasswordDetailsBubble(form);
  }
  void MaybeShowSavePasswordPrimingPromo(const GURL& current_url) override {
    StubPasswordManagerClient::MaybeShowSavePasswordPrimingPromo(
        current_url);
  }
  std::unique_ptr<PasswordCrossDomainConfirmationPopupController>
  ShowCrossDomainConfirmationPopup(const gfx::RectF& element_bounds,
                                   base::i18n::TextDirection text_direction,
                                   const GURL& domain,
                                   const std::u16string& password_hostname,
                                   bool show_warning_text,
                                   base::OnceClosure confirmation_callback)
      override {
    return StubPasswordManagerClient::ShowCrossDomainConfirmationPopup(
        element_bounds, text_direction, domain, password_hostname,
        show_warning_text, std::move(confirmation_callback));
  }

  // The two base classes are siblings, so inherited overrides from
  // StubPasswordManagerClient only cover the Stub subobject path. The
  // remaining pure virtuals need explicit forwarding overrides here to
  // become the unique final overrider for the joined class.
  void AutomaticPasswordSave(
      std::unique_ptr<PasswordFormManagerForUI> saved_form_manager,
      bool is_update_confirmation) override {
    StubPasswordManagerClient::AutomaticPasswordSave(
        std::move(saved_form_manager), is_update_confirmation);
  }
  void FocusedInputChanged(
      PasswordManagerDriver* driver,
      autofill::FieldRendererId focused_field_id,
      autofill::mojom::FocusedFieldType focused_field_type) override {
    StubPasswordManagerClient::FocusedInputChanged(
        driver, focused_field_id, focused_field_type);
  }
  PasswordStoreInterface* GetAccountPasswordStore() const override {
    return StubPasswordManagerClient::GetAccountPasswordStore();
  }
  affiliations::AffiliationService* GetAffiliationService() override {
    return StubPasswordManagerClient::GetAffiliationService();
  }
  PrefService* GetLocalStatePrefs() const override {
    return StubPasswordManagerClient::GetLocalStatePrefs();
  }
  PasswordReuseManager* GetPasswordReuseManager() const override {
    return StubPasswordManagerClient::GetPasswordReuseManager();
  }
  PrefService* GetPrefs() const override {
    return StubPasswordManagerClient::GetPrefs();
  }
  PasswordStoreInterface* GetProfilePasswordStore() const override {
    return StubPasswordManagerClient::GetProfilePasswordStore();
  }
  const syncer::SyncService* GetSyncService() const override {
    return StubPasswordManagerClient::GetSyncService();
  }
  void HideManualFallbackForSaving() override {
    StubPasswordManagerClient::HideManualFallbackForSaving();
  }
  bool IsPasswordChangeOngoing() override {
    return StubPasswordManagerClient::IsPasswordChangeOngoing();
  }
  void NotifyKeychainError() override {
    StubPasswordManagerClient::NotifyKeychainError();
  }
  void NotifyStorePasswordCalled() override {
    StubPasswordManagerClient::NotifyStorePasswordCalled();
  }
  void NotifySuccessfulLoginWithExistingPassword(
      std::unique_ptr<password_manager::PasswordFormManagerForUI>
          submitted_manager) override {
    StubPasswordManagerClient::NotifySuccessfulLoginWithExistingPassword(
        std::move(submitted_manager));
  }
  void NotifyUserAutoSignin(
      std::vector<std::unique_ptr<PasswordForm>> local_forms,
      const url::Origin& origin) override {
    StubPasswordManagerClient::NotifyUserAutoSignin(std::move(local_forms),
                                                    origin);
  }
  void NotifyUserCouldBeAutoSignedIn(
      std::unique_ptr<PasswordForm> form) override {
    StubPasswordManagerClient::NotifyUserCouldBeAutoSignedIn(std::move(form));
  }
  bool PromptUserToChooseCredentials(
      std::vector<std::unique_ptr<PasswordForm>> local_forms,
      const url::Origin& origin,
      CredentialsCallback callback) override {
    return StubPasswordManagerClient::PromptUserToChooseCredentials(
        std::move(local_forms), origin, std::move(callback));
  }
  void PromptUserToMovePasswordToAccount(
      std::unique_ptr<PasswordFormManagerForUI> form_to_move) override {
    StubPasswordManagerClient::PromptUserToMovePasswordToAccount(
        std::move(form_to_move));
  }
  bool PromptUserToSaveOrUpdatePassword(
      std::unique_ptr<PasswordFormManagerForUI> form_to_save,
      bool is_update) override {
    return StubPasswordManagerClient::PromptUserToSaveOrUpdatePassword(
        std::move(form_to_save), is_update);
  }
  void ShowManualFallbackForSaving(
      std::unique_ptr<PasswordFormManagerForUI> form_to_save,
      bool has_generated_password,
      bool is_update) override {
    StubPasswordManagerClient::ShowManualFallbackForSaving(
        std::move(form_to_save), has_generated_password, is_update);
  }

  MOCK_METHOD(autofill::LogManager*, GetCurrentLogManager, (), (override));
  MOCK_METHOD(void,
              OnRequestAutofill,
              (PasswordManagerDriver* driver,
               const GURL& page_origin,
               autofill::FormRendererId form_id,
               autofill::mojom::OhosPasswordFormAutofillState state,
               const autofill::InputFillRequestData& username_data,
               const autofill::InputFillRequestData& password_data),
              (override));
  MOCK_METHOD(void,
              PreSuppressKeyboardIfNeed,
              (PasswordManagerDriver* driver,
               const GURL& page_origin,
               autofill::FormRendererId form_id,
               autofill::mojom::OhosPasswordFormAutofillState state,
               const autofill::InputFillRequestData& username_data,
               const autofill::InputFillRequestData& password_data),
              (override));
};

}  // namespace

TEST_F(ContentPasswordManagerDriverTest, OnRequestAutofill) {
  std::unique_ptr<ContentPasswordManagerDriver> driver(
      new ContentPasswordManagerDriverExt(main_rfh(), &password_manager_client_));
  
  autofill::FormRendererId id;
  autofill::InputFillRequestData username_data;
  autofill::InputFillRequestData password_data;
  ASSERT_NO_FATAL_FAILURE(driver->OnRequestAutofill(id, autofill::mojom::OhosPasswordFormAutofillState::kNotRequested,
    username_data, password_data));
}

TEST_F(ContentPasswordManagerDriverTest, PreSuppressKeyboardIfNeed) {
  std::unique_ptr<ContentPasswordManagerDriver> driver(
      new ContentPasswordManagerDriverExt(main_rfh(),
                                          &password_manager_client_));

  autofill::FormRendererId id;
  autofill::InputFillRequestData username_data;
  autofill::InputFillRequestData password_data;
  ASSERT_NO_FATAL_FAILURE(driver->PreSuppressKeyboardIfNeed(
      id, autofill::mojom::OhosPasswordFormAutofillState::kNotRequested,
      username_data, password_data));
}

TEST_F(ContentPasswordManagerDriverTest, AutofillSurfaceClosed) {
  std::unique_ptr<ContentPasswordManagerDriver> driver(
      new ContentPasswordManagerDriverExt(main_rfh(), &password_manager_client_));
  ASSERT_TRUE(driver);
  ASSERT_NO_FATAL_FAILURE(driver->AutofillSurfaceClosed(true));
}

TEST_F(ContentPasswordManagerDriverTest, SendParsedPasswordFormToRenderer) {
  std::unique_ptr<ContentPasswordManagerDriver> driver(
      new ContentPasswordManagerDriverExt(main_rfh(), &password_manager_client_));
  ASSERT_TRUE(driver);
  PasswordFormFillData fill_data = GetTestPasswordFormFillData();
  ASSERT_NO_FATAL_FAILURE(driver->SendParsedPasswordFormToRenderer(fill_data));
}

// Verifies that OnRequestAutofill forwards the committed page origin to
// the ext client. SetLastCommittedUrl is used instead of NavigateAndCommit
// because the isolated device run reports a non-zero exit code once a
// navigation creates a RenderWidgetHost.
TEST_F(ContentPasswordManagerDriverTest, OnRequestAutofillPassesOrigin) {
  content::RenderFrameHostImpl::From(main_rfh())
      ->SetLastCommittedUrl(GURL("https://foo.com/login"));

  RecordingPasswordManagerClient client;
  ContentPasswordManagerDriverExt driver(main_rfh(), client.AsStubClient());

  autofill::FormRendererId id;
  autofill::InputFillRequestData username_data;
  autofill::InputFillRequestData password_data;
  // InputFillRequestData has no operator==, so match the fill data
  // freely and rely on the origin/form/state matchers above.
  EXPECT_CALL(client,
              OnRequestAutofill(
                  _, GURL("https://foo.com/"), id,
                  autofill::mojom::OhosPasswordFormAutofillState::kNotRequested,
                  _, _));
  ASSERT_NO_FATAL_FAILURE(
      driver.OnRequestAutofill(
          id, autofill::mojom::OhosPasswordFormAutofillState::kNotRequested,
          username_data, password_data));
}

// Verifies that PreSuppressKeyboardIfNeed forwards the committed page
// origin to the ext client. SetLastCommittedUrl avoids the RenderWidgetHost
// creation that makes isolated device runs exit with a non-zero code.
TEST_F(ContentPasswordManagerDriverTest, PreSuppressKeyboardPassesOrigin) {
  content::RenderFrameHostImpl::From(main_rfh())
      ->SetLastCommittedUrl(GURL("https://foo.com/login"));

  RecordingPasswordManagerClient client;
  ContentPasswordManagerDriverExt driver(main_rfh(), client.AsStubClient());

  autofill::FormRendererId id;
  autofill::InputFillRequestData username_data;
  autofill::InputFillRequestData password_data;
  // InputFillRequestData has no operator==, so match the fill data
  // freely and rely on the origin/form/state matchers above.
  EXPECT_CALL(client,
              PreSuppressKeyboardIfNeed(
                  _, GURL("https://foo.com/"), id,
                  autofill::mojom::OhosPasswordFormAutofillState::kNotRequested,
                  _, _));
  ASSERT_NO_FATAL_FAILURE(
      driver.PreSuppressKeyboardIfNeed(
          id, autofill::mojom::OhosPasswordFormAutofillState::kNotRequested,
          username_data, password_data));
}

// Verifies that AutofillSurfaceClosed forwards the flag to the bound
// PasswordAutofillAgent. The fixture binder is available on main_rfh()
// without a navigation, so no RenderWidgetHost is created here.
TEST_F(ContentPasswordManagerDriverTest,
       AutofillSurfaceClosedForwardsToAgent) {
  ContentPasswordManagerDriverExt driver(main_rfh(), &password_manager_client_);
  EXPECT_CALL(fake_agent_, AutofillSurfaceClosed(true));
  ASSERT_NO_FATAL_FAILURE(driver.AutofillSurfaceClosed(true));
  base::RunLoop().RunUntilIdle();
}

// Verifies that SendParsedPasswordFormToRenderer forwards the parsed form
// data to the bound PasswordAutofillAgent. The fixture binder is available
// on main_rfh() without a navigation.
TEST_F(ContentPasswordManagerDriverTest,
       SendParsedFormForwardsToAgent) {
  ContentPasswordManagerDriverExt driver(main_rfh(), &password_manager_client_);
  PasswordFormFillData fill_data = GetTestPasswordFormFillData();
  EXPECT_CALL(fake_agent_, SetParsedPasswordForm).Times(1);
  ASSERT_NO_FATAL_FAILURE(driver.SendParsedPasswordFormToRenderer(fill_data));
  base::RunLoop().RunUntilIdle();
}

}