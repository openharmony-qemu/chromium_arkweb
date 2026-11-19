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
#include "base/functional/bind.h"
#include "components/autofill/content/browser/test_autofill_client_injector.h"
#include "components/autofill/content/browser/test_content_autofill_client.h"
#include "components/autofill/content/common/mojom/autofill_agent.mojom.h"
#include "components/password_manager/core/browser/stub_password_manager_client.h"
#include "mojo/public/cpp/bindings/associated_receiver.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"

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

// Verifies the three-argument FillAccountSuggestion overload. It goes
// through PasswordAutofillManager, so it must not reach the renderer-side
// PasswordAutofillAgent. Only the no-crash behavior is asserted because
// PasswordAutofillManager is a concrete member of the driver. The call is
// made through the ext type because the base pointer only sees the
// two-argument virtual overload and the harness has no committed URL,
// so the cross-origin guard drops the request.
TEST_F(ContentPasswordManagerDriverTest, FillAccountSuggestionWithUrl) {
  ContentPasswordManagerDriverExt driver(main_rfh(),
                                         &password_manager_client_);
  ASSERT_NO_FATAL_FAILURE(driver.FillAccountSuggestion(
      GURL("https://foo.com/"), u"user", u"pass"));
  base::RunLoop().RunUntilIdle();
}

#if BUILDFLAG(ARKWEB_PASSWORD_AUTOFILL)
namespace {

// Minimal fake that only records FillAccountSuggestion calls. All other
// mojom::AutofillAgent methods have empty default implementations.
class RecordingAutofillAgent : public autofill::mojom::AutofillAgent {
 public:
  void BindPendingReceiver(mojo::ScopedInterfaceEndpointHandle handle) {
    receivers_.Add(this, mojo::PendingAssociatedReceiver<
                             autofill::mojom::AutofillAgent>(
                             std::move(handle)));
  }

  void FillAccountSuggestion(const std::u16string& username,
                             const std::u16string& password) override {
    usernames_.push_back(username);
    passwords_.push_back(password);
  }

  const std::vector<std::u16string>& usernames() { return usernames_; }
  const std::vector<std::u16string>& passwords() { return passwords_; }

 private:
  // autofill::mojom::AutofillAgent. The methods below are unused in these
  // tests and keep the agent non-abstract with no-op behavior.
  void TriggerFormExtraction() override {}
  void TriggerFormExtractionWithResponse(
      TriggerFormExtractionWithResponseCallback callback) override {}
  void ApplyFieldsAction(
      ::autofill::mojom::FormActionType action_type,
      ::autofill::mojom::ActionPersistence action_persistence,
      const std::vector<::autofill::FormFieldData::FillData>& fields)
      override {}
  void ApplyFieldAction(::autofill::mojom::FieldActionType action_type,
                        ::autofill::mojom::ActionPersistence action_persistence,
                        ::autofill::FieldRendererId field,
                        const std::u16string& value) override {}
  void ExtractFormWithField(
      ::autofill::FieldRendererId field_id,
      ExtractFormWithFieldCallback callback) override {}
  void ExtractLabeledTextNodeValue(
      const std::u16string& value_regex,
      const std::u16string& label_regex,
      uint32_t number_of_ancestor_levels_to_search,
      ExtractLabeledTextNodeValueCallback callback) override {}
  void FieldTypePredictionsAvailable(
      const std::vector<::autofill::FormDataPredictions>& forms) override {}
  void ExposeDomNodeIds() override {}
  void ClearPreviewedForm() override {}
  void TriggerSuggestions(
      ::autofill::FieldRendererId field,
      ::autofill::mojom::AutofillSuggestionTriggerSource trigger_source)
      override {}
  void SetSuggestionAvailability(
      ::autofill::FieldRendererId field,
      ::autofill::mojom::AutofillSuggestionAvailability suggestion_availability)
      override {}
  void AcceptDataListSuggestion(::autofill::FieldRendererId field,
                                const std::u16string& value) override {}
  void PreviewPasswordSuggestion(const std::u16string& username,
                                 const std::u16string& password) override {}
  void PreviewPasswordGenerationSuggestion(
      const std::u16string& password) override {}
  void GetPotentialLastFourCombinationsForStandaloneCvc(
      GetPotentialLastFourCombinationsForStandaloneCvcCallback callback)
      override {}
  void DispatchEmailVerifiedEvent(::autofill::FieldRendererId field_id,
                                  const std::string& presentation_token)
      override {}

  std::vector<std::u16string> usernames_;
  std::vector<std::u16string> passwords_;
  mojo::AssociatedReceiverSet<autofill::mojom::AutofillAgent> receivers_;
};

// Fixture that installs an autofill::ContentAutofillClient on the harness
// WebContents, so ContentAutofillDriver::GetForRenderFrameHost finds a
// ContentAutofillDriverFactory instead of dereferencing a null client.
class ContentPasswordManagerDriverAutofillTest
    : public ContentPasswordManagerDriverTest {
 public:
  void SetUp() override {
    ContentPasswordManagerDriverTest::SetUp();
    web_contents()->GetPrimaryMainFrame()->GetRemoteAssociatedInterfaces()
        ->OverrideBinderForTesting(
            autofill::mojom::AutofillAgent::Name_,
            base::BindRepeating(&RecordingAutofillAgent::BindPendingReceiver,
                                base::Unretained(&autofill_agent_)));
    // DriverForFrame drops requests for frames that are not live, so the
    // main frame is marked live here. InitializeRenderFrameIfNeeded avoids
    // a navigation, which would create a RenderWidgetHost and make
    // isolated device runs exit with a non-zero code.
    content::RenderFrameHostTester::For(main_rfh())
        ->InitializeRenderFrameIfNeeded();
  }

 protected:
  autofill::TestAutofillClientInjector<autofill::TestContentAutofillClient>
      autofill_client_injector_;
  RecordingAutofillAgent autofill_agent_;
};

}  // namespace

// Verifies that the two-argument FillAccountSuggestion overload forwards
// the credentials to the AutofillAgent of the frame. The fixture installs
// an AutofillClient so GetForRenderFrameHost returns a live driver.
TEST_F(ContentPasswordManagerDriverAutofillTest,
       FillAccountSuggestionForwardsToAutofillAgent) {
  ContentPasswordManagerDriverExt driver(main_rfh(),
                                         &password_manager_client_);
  ASSERT_NO_FATAL_FAILURE(driver.FillAccountSuggestion(u"user", u"pass"));
  base::RunLoop().RunUntilIdle();
  ASSERT_EQ(autofill_agent_.usernames().size(), 1u);
  EXPECT_EQ(autofill_agent_.usernames()[0], u"user");
  EXPECT_EQ(autofill_agent_.passwords()[0], u"pass");
}

// Verifies that the three-argument FillAccountSuggestion overload
// forwards to the AutofillAgent when the requested URL is same-origin
// with the last committed URL.
TEST_F(ContentPasswordManagerDriverAutofillTest,
       FillAccountSuggestionSameOriginForwards) {
  content::RenderFrameHostImpl::From(main_rfh())
      ->SetLastCommittedUrl(GURL("https://foo.com/login"));

  ContentPasswordManagerDriverExt driver(main_rfh(),
                                         &password_manager_client_);
  ASSERT_NO_FATAL_FAILURE(driver.FillAccountSuggestion(
      GURL("https://foo.com/"), u"user", u"pass"));
  base::RunLoop().RunUntilIdle();
  ASSERT_EQ(autofill_agent_.usernames().size(), 1u);
  EXPECT_EQ(autofill_agent_.usernames()[0], u"user");
  EXPECT_EQ(autofill_agent_.passwords()[0], u"pass");
}

// Verifies that the three-argument FillAccountSuggestion overload drops
// cross-origin requests without touching the AutofillAgent.
TEST_F(ContentPasswordManagerDriverAutofillTest,
       FillAccountSuggestionCrossOriginDropped) {
  content::RenderFrameHostImpl::From(main_rfh())
      ->SetLastCommittedUrl(GURL("https://foo.com/login"));

  ContentPasswordManagerDriverExt driver(main_rfh(),
                                         &password_manager_client_);
  ASSERT_NO_FATAL_FAILURE(driver.FillAccountSuggestion(
      GURL("https://bar.com/"), u"user", u"pass"));
  base::RunLoop().RunUntilIdle();
  EXPECT_TRUE(autofill_agent_.usernames().empty());
}
#endif  // BUILDFLAG(ARKWEB_PASSWORD_AUTOFILL)

}