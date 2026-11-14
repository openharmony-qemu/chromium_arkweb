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

#include "base/test/bind.h"
#define private public
#include "arkweb/chromium_ext/media/base/ohos/ohos_media_drm_bridge_client.h"
#include "arkweb/chromium_ext/media/base/ohos/ohos_media_drm_bridge.h"
#undef private
#include "base/functional/bind.h"
#include "base/memory/safe_ref.h"
#include "base/test/test_simple_task_runner.h"
#include "media/base/cdm_promise.h"
#include "media/base/content_decryption_module.h"
#include "arkweb/chromium_ext/media/base/ohos/ohos_media_crypto_context_impl.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/ohos_ndk/includes/ohos_adapter/drm_adapter.h"
#if BUILDFLAG(ARKWEB_ENABLE_WISEPLAY)
#include "media/cdm/wiseplay_cdm_common.h"
#endif

namespace media {

const uint8_t kWidevineUuid[16] = {0xED, 0xEF, 0x8B, 0xA9, 0x79, 0xD6,
                                   0x4A, 0xCE, 0xA3, 0xC8, 0x27, 0xDC,
                                   0xD5, 0x1D, 0x21, 0xED};

class MockSimpleCdmPromise : public SimpleCdmPromise {
 public:
  MOCK_METHOD(void, resolve, (), (override));
  MOCK_METHOD(void,
              reject,
              (Exception exception_code,
               uint32_t system_code,
               const std::string& error_message),
              (override));
};

class MockNewSessionCdmPromise : public media::CdmPromiseTemplate<std::string> {
 public:
  MOCK_METHOD(void, resolve, (const std::string& result), (override));
  MOCK_METHOD(void,
              reject,
              (Exception exception_code,
               uint32_t system_code,
               const std::string& error_message),
              (override));
};

class MockOHOSMediaCryptoContext : public OHOSMediaCryptoContext {
 public:
  MOCK_METHOD(void,
              SetOHOSMediaCryptoReadyCB,
              (OHOSMediaCryptoReadyCB media_crypto_ready_cb),
              (override));
  MOCK_METHOD(void,
              ReleaseInnerResource,
              (),
              (override));
  MOCK_METHOD(std::vector<uint8_t>,
              GetUUID,
              (),
              (override));
};

class MockProvisionFetcher : public ProvisionFetcher {
 public:
  MOCK_METHOD(void,
              Retrieve,
              (const GURL&, const std::string&, ResponseCB),
              (override));
  MOCK_METHOD(void,
              RetrieveWiseplayLicense,
              (const GURL&, const std::string&, ResponseCB),
              (override));
};

class OHOSMediaDrmBridgeTest : public testing::Test {
 public:
  void OnMediaCryptoReady(void* session, bool requires_secure_video_codec) {
    is_run_ = true;
  }

 protected:
  OHOSMediaDrmBridgeTest() = default;
  ~OHOSMediaDrmBridgeTest() override = default;

  void SetUp() override {
    is_run_ = false;
    std::vector<uint8_t> scheme_uuid = {0x10, 0x31};
    std::string origin_id = "example_origin_id";
    OHOSMediaDrmBridge::SecurityLevel security_level =
        OHOSMediaDrmBridge::SECURITY_LEVEL_DEFAULT;
    bool requires_media_crypto = true;
    scoped_refptr<base::SingleThreadTaskRunner> task_runner(
        base::MakeRefCounted<base::TestSimpleTaskRunner>());
    base::SingleThreadTaskRunner::CurrentDefaultHandle sttcd(task_runner);
    std::unique_ptr<OHOSMediaDrmStorageBridge> storage =
        std::make_unique<OHOSMediaDrmStorageBridge>();
    media_drm_bridge_ = std::make_unique<OHOSMediaDrmBridge>(
        scheme_uuid, origin_id, security_level, requires_media_crypto,
        std::move(storage), create_fetcher_cb, session_message_cb,
        session_closed_cb, session_keys_change_cb,
        session_expiration_update_cb);
    cdm_promise_adapter_ = std::make_unique<CdmPromiseAdapter>();
    media_crypto_ready_cb_ = std::make_unique<MockOHOSMediaCryptoContext>();
    ohos_drm_callback_ =
        std::make_unique<OHOSDrmCallback>(task_runner,
                                          media_drm_bridge_->GetWeakPtr());
  }

  void TearDown() override {
    media_drm_bridge_.release();
    cdm_promise_adapter_.reset();
    media_crypto_ready_cb_.reset();
    ohos_drm_callback_.reset();
  }
  std::unique_ptr<OHOSMediaDrmBridge> media_drm_bridge_;
  std::unique_ptr<CdmPromiseAdapter> cdm_promise_adapter_;
  std::unique_ptr<MockOHOSMediaCryptoContext> media_crypto_ready_cb_;
  CreateFetcherCB create_fetcher_cb;
  std::unique_ptr<OHOSDrmCallback> ohos_drm_callback_;
  SessionMessageCB session_message_cb;
  SessionClosedCB session_closed_cb;
  SessionKeysChangeCB session_keys_change_cb;
  SessionExpirationUpdateCB session_expiration_update_cb;
  bool is_run_;
  base::WeakPtrFactory<OHOSMediaDrmBridgeTest> weak_factory_{this};
};

TEST_F(OHOSMediaDrmBridgeTest, IsKeySystemSupported) {
  const std::string key_system = "com.test.drm";
  media_drm_bridge_->IsKeySystemSupported(key_system);
  EXPECT_FALSE(media_drm_bridge_->IsKeySystemSupported(key_system));
}

TEST_F(OHOSMediaDrmBridgeTest, IsPersistentLicenseTypeSupported) {
  const std::string key_system = "key_system";
  auto result = media_drm_bridge_->IsPersistentLicenseTypeSupported(key_system);
  EXPECT_TRUE(result);
}

TEST_F(OHOSMediaDrmBridgeTest, IsKeySystemSupportedWithType) {
  const std::string key_system = "key_system";
  const std::string container_mime_type = "container_mime_type_";
  auto result = media_drm_bridge_->IsKeySystemSupportedWithType(
      key_system, container_mime_type);
  EXPECT_FALSE(result);
}

TEST_F(OHOSMediaDrmBridgeTest, IsKeySystemSupportedWithType002) {
  const std::string key_system = "com.widevine.alpha";
  const std::string container_mime_type = "video/mp4";
  auto result = media_drm_bridge_->IsKeySystemSupportedWithType(
      key_system, container_mime_type);
  EXPECT_FALSE(result);
}

TEST_F(OHOSMediaDrmBridgeTest, GetPlatformKeySystemNames) {
  auto result = media_drm_bridge_->GetPlatformKeySystemNames();
  EXPECT_FALSE(result.empty());
}

TEST_F(OHOSMediaDrmBridgeTest, GetUUID) {
  const std::string key_system = "key_system";
  auto result = media_drm_bridge_->GetUUID(key_system);
  EXPECT_TRUE(result.empty());
}

TEST_F(OHOSMediaDrmBridgeTest, CreateInternal) {
  std::vector<uint8_t> scheme_uuid_ = {0x10, 0x31};
  std::string origin_id_ = "example_origin_id";
  OHOSMediaDrmBridge::SecurityLevel security_level_ =
      OHOSMediaDrmBridge::SECURITY_LEVEL_DEFAULT;
  bool requires_media_crypto_ = true;
  scoped_refptr<base::SingleThreadTaskRunner> task_runner(
      base::MakeRefCounted<base::TestSimpleTaskRunner>());
  base::SingleThreadTaskRunner::CurrentDefaultHandle sttcd(task_runner);
  std::unique_ptr<OHOSMediaDrmStorageBridge> storage =
      std::make_unique<OHOSMediaDrmStorageBridge>();
  CreateFetcherCB create_fetcher_cb_;
  SessionMessageCB session_message_cb_;
  SessionClosedCB session_closed_cb_;
  SessionKeysChangeCB session_keys_change_cb_;
  SessionExpirationUpdateCB session_expiration_update_cb_;
  auto media_drm_bridge = OHOSMediaDrmBridge::CreateInternal(scheme_uuid_, origin_id_, security_level_,
                                    requires_media_crypto_, std::move(storage),
                                    create_fetcher_cb_, session_message_cb_,
                                    session_closed_cb_, session_keys_change_cb_,
                                    session_expiration_update_cb_);
  ASSERT_NE(media_drm_bridge, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, SetServerCertificate001) {
  std::unique_ptr<MockSimpleCdmPromise> mock_promise =
      std::make_unique<MockSimpleCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  std::vector<uint8_t> certificate = {0x00, 0x01, 0x02, 0x03};
  media_drm_bridge_->SetServerCertificate(certificate, std::move(mock_promise));
  ASSERT_EQ(mock_promise, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, SetServerCertificate002) {
  std::unique_ptr<MockSimpleCdmPromise> mock_promise =
      std::make_unique<MockSimpleCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  std::vector<uint8_t> certificate = {0x00, 0x01, 0x02, 0x03};
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  media_drm_bridge_->SetServerCertificate(certificate, std::move(mock_promise));
  ASSERT_EQ(mock_promise, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, CreateSessionAndGenerateRequest001) {
  media::EmeInitDataType init_data_type = media::EmeInitDataType::WEBM;
  std::vector<uint8_t> init_data = {0x00, 0x01, 0x02, 0x03};
  CdmSessionType session_type = CdmSessionType::kTemporary;
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  auto media_drm_bridge_client = std::make_unique<OHOSMediaDrmBridgeClient>();
  SetMediaDrmBridgeClient(media_drm_bridge_client.get());
  media_drm_bridge_->CreateSessionAndGenerateRequest(
      session_type, init_data_type, init_data, std::move(mock_promise));
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, CreateSessionAndGenerateRequest002) {
  media::EmeInitDataType init_data_type = media::EmeInitDataType::WEBM;
  std::vector<uint8_t> init_data = {0x00, 0x01, 0x02, 0x03};
  CdmSessionType session_type = CdmSessionType::kTemporary;
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  auto media_drm_bridge_client = std::make_unique<OHOSMediaDrmBridgeClient>();
  SetMediaDrmBridgeClient(media_drm_bridge_client.get());
  media_drm_bridge_->CreateSessionAndGenerateRequest(
      session_type, init_data_type, init_data, std::move(mock_promise));
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, CreateSessionAndGenerateRequest003) {
  media::EmeInitDataType init_data_type = media::EmeInitDataType::WEBM;
  std::vector<uint8_t> init_data = {0x00, 0x01, 0x02, 0x03};
  CdmSessionType session_type = CdmSessionType::kTemporary;
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  auto media_drm_bridge_client = std::make_unique<OHOSMediaDrmBridgeClient>();
  SetMediaDrmBridgeClient(media_drm_bridge_client.get());
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWiseplayUuid), std::end(kWiseplayUuid));
  media_drm_bridge_->properties_ = nullptr;
  media_drm_bridge_->CreateSessionAndGenerateRequest(
      session_type, init_data_type, init_data, std::move(mock_promise));
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  ASSERT_NE(media_drm_bridge_->properties_, nullptr);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, LoadSession001) {
  const std::string session_id = "session_id";
  CdmSessionType session_type = CdmSessionType::kTemporary;
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  media_drm_bridge_->LoadSession(session_type, session_id,
                                 std::move(mock_promise));
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, LoadSession002) {
  const std::string session_id = "session_id";
  CdmSessionType session_type = CdmSessionType::kPersistentLicense;
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->LoadSession(session_type, session_id,
                                 std::move(mock_promise));
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, LoadSession003) {
  const std::string session_id = "session_id";
  CdmSessionType session_type = CdmSessionType::kPersistentLicense;
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  testing::Mock::AllowLeak(mock_promise.get());
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  media_drm_bridge_->LoadSession(session_type, session_id,
                                 std::move(mock_promise));
  ASSERT_EQ(media_drm_bridge_->properties_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, LoadSession004) {
  const std::string session_id = "session_id";
  CdmSessionType session_type = CdmSessionType::kPersistentLicense;
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  testing::Mock::AllowLeak(mock_promise.get());
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWiseplayUuid), std::end(kWiseplayUuid));
  media_drm_bridge_->LoadSession(session_type, session_id,
                                 std::move(mock_promise));
  ASSERT_NE(media_drm_bridge_->properties_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, UpdateSession001) {
  const std::string session_id = "session_id";
  const std::vector<uint8_t> response = {1};
  std::unique_ptr<MockSimpleCdmPromise> mock_promise =
      std::make_unique<MockSimpleCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  media_drm_bridge_->UpdateSession(session_id, response,
                                   std::move(mock_promise));
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, UpdateSession002) {
  const std::string session_id = "session_id";
  const std::vector<uint8_t> response = {1};
  std::unique_ptr<MockSimpleCdmPromise> mock_promise =
      std::make_unique<MockSimpleCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->UpdateSession(session_id, response,
                                   std::move(mock_promise));
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, CloseSession001) {
  const std::string session_id = "session_id";
  std::unique_ptr<MockSimpleCdmPromise> mock_promise =
      std::make_unique<MockSimpleCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  media_drm_bridge_->CloseSession(session_id, std::move(mock_promise));
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, CloseSession002) {
  const std::string session_id = "session_id";
  std::unique_ptr<MockSimpleCdmPromise> mock_promise =
      std::make_unique<MockSimpleCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->CloseSession(session_id, std::move(mock_promise));
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, RemoveSession001) {
  const std::string session_id = "session_id";
  std::unique_ptr<MockSimpleCdmPromise> mock_promise =
      std::make_unique<MockSimpleCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  media_drm_bridge_->RemoveSession(session_id, std::move(mock_promise));
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, RemoveSession002) {
  const std::string session_id = "session_id";
  std::unique_ptr<MockSimpleCdmPromise> mock_promise =
      std::make_unique<MockSimpleCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->RemoveSession(session_id, std::move(mock_promise));
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, GetCdmContext) {
  auto result = media_drm_bridge_->GetCdmContext();
  ASSERT_NE(result, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, DeleteOnCorrectThread) {
  media_drm_bridge_->DeleteOnCorrectThread();
  ASSERT_NE(media_drm_bridge_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, RegisterEventCB) {
  base::RepeatingCallback<void(const media::CdmContext::Event)> event_cb =
      base::BindRepeating([](const media::CdmContext::Event event) -> void {});
  scoped_refptr<base::SingleThreadTaskRunner> task_runner(
      base::MakeRefCounted<base::TestSimpleTaskRunner>());
  base::SingleThreadTaskRunner::CurrentDefaultHandle sttcd(task_runner);
  auto result = media_drm_bridge_->RegisterEventCB(event_cb);
  ASSERT_NE(result, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, GetOHOSMediaCryptoContext) {
  auto result = media_drm_bridge_->GetOHOSMediaCryptoContext();
  ASSERT_NE(result, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, IsSecureCodecRequired001) {
  auto result = media_drm_bridge_->IsSecureCodecRequired();
  ASSERT_EQ(result, false);
}

TEST_F(OHOSMediaDrmBridgeTest, IsSecureCodecRequired002) {
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWidevineUuid), std::end(kWidevineUuid));
  auto result = media_drm_bridge_->IsSecureCodecRequired();
  ASSERT_EQ(result, false);
}

TEST_F(OHOSMediaDrmBridgeTest, Provision) {
  base::OnceCallback<void(bool)> provisioning_complete_cb =
      base::BindOnce([](bool success) {});
  media_drm_bridge_->Provision(std::move(provisioning_complete_cb));
  ASSERT_NE(media_drm_bridge_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, Unprovision) {
  media_drm_bridge_->Unprovision();
  ASSERT_NE(media_drm_bridge_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, ResolvePromise) {
  uint32_t promise_id = 1;
  media_drm_bridge_->ResolvePromise(promise_id);
  ASSERT_NE(cdm_promise_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, ResolvePromiseWithSession) {
  uint32_t promise_id = 1;
  const std::string session_id = "session_id";
  media_drm_bridge_->ResolvePromiseWithSession(promise_id, session_id);
  ASSERT_NE(cdm_promise_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, RejectPromise) {
  uint32_t promise_id = 1;
  CdmPromise::Exception exception_code = {
      CdmPromise::Exception::NOT_SUPPORTED_ERROR};
  std::string error_message = "error_message";
  media_drm_bridge_->RejectPromise(promise_id, exception_code, error_message);
  ASSERT_NE(cdm_promise_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, SetOHOSMediaCryptoReadyCB001) {
  ASSERT_FALSE(is_run_);
  MockOHOSMediaCryptoContext::OHOSMediaCryptoReadyCB media_crypto_ready_cb =
      base::BindOnce(&OHOSMediaDrmBridgeTest::OnMediaCryptoReady,
                     weak_factory_.GetSafeRef());
  media_drm_bridge_->SetOHOSMediaCryptoReadyCB(
      std::move(media_crypto_ready_cb));
  ASSERT_NE(media_crypto_ready_cb_, nullptr);
  ASSERT_FALSE(is_run_);
}

TEST_F(OHOSMediaDrmBridgeTest, SetOHOSMediaCryptoReadyCB002) {
  ASSERT_FALSE(is_run_);
  MockOHOSMediaCryptoContext::OHOSMediaCryptoReadyCB media_crypto_ready_cb;
  media_drm_bridge_->SetOHOSMediaCryptoReadyCB(
      std::move(media_crypto_ready_cb));
  ASSERT_TRUE(media_drm_bridge_->media_crypto_ready_cb_.is_null());
  ASSERT_FALSE(is_run_);
}

TEST_F(OHOSMediaDrmBridgeTest, SetOHOSMediaCryptoReadyCB003) {
  ASSERT_FALSE(is_run_);
  MockOHOSMediaCryptoContext::OHOSMediaCryptoReadyCB media_crypto_ready_cb =
      base::BindOnce(&OHOSMediaDrmBridgeTest::OnMediaCryptoReady,
                     weak_factory_.GetSafeRef());
  media_drm_bridge_->ohos_media_key_session_ = reinterpret_cast<void*>(0x1234);
  ASSERT_NE(media_drm_bridge_->ohos_media_key_session_, nullptr);
  media_drm_bridge_->SetOHOSMediaCryptoReadyCB(
      std::move(media_crypto_ready_cb));
  ASSERT_TRUE(is_run_);
}

TEST_F(OHOSMediaDrmBridgeTest, OnOHOSMediaCryptoReady001) {
  media_drm_bridge_->OnOHOSMediaCryptoReady(nullptr);
  ASSERT_EQ(media_drm_bridge_->ohos_media_key_session_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnOHOSMediaCryptoReady002) {
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWiseplayUuid), std::end(kWiseplayUuid));
  media_drm_bridge_->drm_status_ =
      OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_CREATE_KEYSYSTEM;
  media_drm_bridge_->OnOHOSMediaCryptoReady(nullptr);
  ASSERT_EQ(
      media_drm_bridge_->drm_status_,
      OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_MEDIA_KEY_SESSION_READY);
}

TEST_F(OHOSMediaDrmBridgeTest, OnProvisionRequest) {
  std::string defaultUrl = "defaultUrl";
  std::string requestData = "requestData";
  media_drm_bridge_->OnProvisionRequest(defaultUrl, requestData);
  ASSERT_NE(media_drm_bridge_->task_runner_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnProvisioningComplete) {
  bool success = true;
  media_drm_bridge_->provisioning_complete_cb_ =
      base::BindOnce([](bool success) {});
  scoped_refptr<base::SingleThreadTaskRunner> task_runner(
      base::MakeRefCounted<base::TestSimpleTaskRunner>());
  base::SingleThreadTaskRunner::CurrentDefaultHandle sttcd1(task_runner);
  media_drm_bridge_->OnProvisioningComplete(success);
  ASSERT_NE(media_drm_bridge_->task_runner_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnPromiseResolved) {
  uint32_t promise_id = 1;
  media_drm_bridge_->OnPromiseResolved(promise_id);
  ASSERT_NE(media_drm_bridge_->task_runner_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnPromiseResolvedWithSession) {
  uint32_t promise_id = 1;
  std::string session_id = "session_id";
  media_drm_bridge_->OnPromiseResolvedWithSession(promise_id, session_id);
  ASSERT_NE(media_drm_bridge_->task_runner_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnPromiseRejected) {
  uint32_t promise_id = 1;
  std::string error_message = "error_message";
  media_drm_bridge_->OnPromiseRejected(promise_id, error_message);
  ASSERT_NE(media_drm_bridge_->task_runner_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageProvisionedResult001) {
  bool result = true;
  ASSERT_NO_FATAL_FAILURE(
      media_drm_bridge_->OnStorageProvisionedResult(result));
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageProvisionedResult002) {
  bool result = true;
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  ASSERT_NO_FATAL_FAILURE(
      media_drm_bridge_->OnStorageProvisionedResult(result));
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageProvisioned) {
  media_drm_bridge_->storage_ = nullptr;
  media_drm_bridge_->OnStorageProvisioned();
  ASSERT_EQ(media_drm_bridge_->storage_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageSaveInfoUpdateResult001) {
  bool result = true;
  media_drm_bridge_->OnStorageSaveInfoUpdateResult(result);
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageSaveInfoUpdateResult002) {
  bool result = true;
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->OnStorageSaveInfoUpdateResult(result);
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageSaveInfoRemoveResult001) {
  bool result = true;
  media_drm_bridge_->OnStorageSaveInfoRemoveResult(result);
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageSaveInfoRemoveResult002) {
  bool result = true;
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->OnStorageSaveInfoRemoveResult(result);
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageSaveInfo) {
  std::vector<uint8_t> ket_set_id = {1};
  std::string mime_type = "mime_type";
  std::string session_id = "session_id";
  int32_t key_type = 1;
  media_drm_bridge_->storage_ = nullptr;
  media_drm_bridge_->OnStorageSaveInfo(ket_set_id, mime_type, session_id,
                                       key_type);
  ASSERT_EQ(media_drm_bridge_->storage_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageLoadInfoResult001) {
  std::vector<uint8_t> ket_set_id = {1};
  std::string mime = "mime_type";
  std::string session_id = "session_id";
  uint32_t key_type = 1;
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->OnStorageLoadInfoResult(session_id, ket_set_id, mime,
                                             key_type);
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageLoadInfoResult002) {
  std::vector<uint8_t> ket_set_id = {1};
  std::string mime = "mime_type";
  std::string session_id = "session_id";
  uint32_t key_type = 1;
  media_drm_bridge_->OnStorageLoadInfoResult(session_id, ket_set_id, mime,
                                             key_type);
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageLoadInfoResult003) {
  std::vector<uint8_t> ket_set_id = {1};
  std::string mime = "mime_type";
  std::string session_id = "session_id";
  uint32_t key_type = 0;
  ASSERT_NO_FATAL_FAILURE(media_drm_bridge_->OnStorageLoadInfoResult(
      session_id, ket_set_id, mime, key_type));
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageLoadInfoResult004) {
  std::vector<uint8_t> ket_set_id = {1};
  std::string mime = "mime_type";
  std::string session_id = "session_id";
  uint32_t key_type = 2;
  ASSERT_NO_FATAL_FAILURE(media_drm_bridge_->OnStorageLoadInfoResult(
      session_id, ket_set_id, mime, key_type));
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageLoadInfoResult005) {
  std::vector<uint8_t> ket_set_id = {1};
  std::string mime = "mime_type";
  std::string session_id = "session_id";
  uint32_t key_type = 3;
  ASSERT_NO_FATAL_FAILURE(media_drm_bridge_->OnStorageLoadInfoResult(
      session_id, ket_set_id, mime, key_type));
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageLoadInfo) {
  std::string session_id = "session_id";
  media_drm_bridge_->storage_ = nullptr;
  media_drm_bridge_->OnStorageLoadInfo(session_id);
  ASSERT_EQ(media_drm_bridge_->storage_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageClearInfoForKeyReleaseResult001) {
  bool result = true;
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->OnStorageClearInfoForKeyReleaseResult(result);
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageClearInfoForKeyReleaseResult002) {
  bool result = true;
  media_drm_bridge_->OnStorageClearInfoForKeyReleaseResult(result);
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageClearInfoForKeyRelease) {
  std::string session_id = "session_id";
  media_drm_bridge_->storage_ = nullptr;
  media_drm_bridge_->OnStorageClearInfoForKeyRelease(session_id);
  ASSERT_EQ(media_drm_bridge_->storage_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageClearInfoForLoadFailResult001) {
  bool result = true;
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->OnStorageClearInfoForLoadFailResult(result);
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageClearInfoForLoadFailResult002) {
  bool result = true;
  media_drm_bridge_->OnStorageClearInfoForLoadFailResult(result);
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageClearInfoForLoadFail) {
  std::string session_id = "session_id";
  media_drm_bridge_->storage_ = nullptr;
  media_drm_bridge_->OnStorageClearInfoForLoadFail(session_id);
  ASSERT_EQ(media_drm_bridge_->storage_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionMessageCallback001) {
  std::string sessionId = "sessionId";
  int32_t type = 1;
  std::vector<uint8_t> message = {0x01, 0x02, 0x03, 0x04, 0x05};
  ASSERT_NO_FATAL_FAILURE(
      ohos_drm_callback_->OnSessionMessage(sessionId, type, message));
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionMessageCallback002) {
  std::string sessionId = "sessionId";
  int32_t type = 1;
  std::vector<uint8_t> message = {0x01, 0x02, 0x03, 0x04, 0x05};
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(
      ohos_drm_callback_->OnSessionMessage(sessionId, type, message));
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionMessage001) {
  std::string sessionId = "sessionId";
  int32_t type = 0;
  std::vector<uint8_t> message = {0x01, 0x02, 0x03, 0x04, 0x05};
  media_drm_bridge_->session_message_cb_ = base::BindRepeating(
      [](const std::string& session_id, CdmMessageType message_type,
         const std::vector<uint8_t>& message) {});
  ASSERT_NE(media_drm_bridge_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(
      media_drm_bridge_->OnSessionMessage(sessionId, type, message));
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionMessage002) {
  std::string sessionId = "sessionId";
  int32_t type = 1;
  std::vector<uint8_t> message = {0x01, 0x02, 0x03, 0x04, 0x05};
  media_drm_bridge_->session_message_cb_ = base::BindRepeating(
      [](const std::string& session_id, CdmMessageType message_type,
         const std::vector<uint8_t>& message) {});
  ASSERT_NE(media_drm_bridge_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(
      media_drm_bridge_->OnSessionMessage(sessionId, type, message));
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionMessage003) {
  std::string sessionId = "sessionId";
  int32_t type = 2;
  std::vector<uint8_t> message = {0x01, 0x02, 0x03, 0x04, 0x05};
  media_drm_bridge_->session_message_cb_ = base::BindRepeating(
      [](const std::string& session_id, CdmMessageType message_type,
         const std::vector<uint8_t>& message) {});
  ASSERT_NE(media_drm_bridge_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(
      media_drm_bridge_->OnSessionMessage(sessionId, type, message));
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionMessage004) {
  std::string sessionId = "sessionId";
  int32_t type = 3;
  std::vector<uint8_t> message = {0x01, 0x02, 0x03, 0x04, 0x05};
  media_drm_bridge_->session_message_cb_ = base::BindRepeating(
      [](const std::string& session_id, CdmMessageType message_type,
         const std::vector<uint8_t>& message) {});
  ASSERT_NE(media_drm_bridge_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(
      media_drm_bridge_->OnSessionMessage(sessionId, type, message));
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionClosed) {
  std::string session_id = "session_id";
  media_drm_bridge_->session_closed_cb_ = base::BindRepeating(
      [](const std::string& session_id, CdmSessionClosedReason reason) {});
  media_drm_bridge_->OnSessionClosed(session_id);
  ASSERT_NE(media_drm_bridge_->task_runner_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionKeysChange001) {
  std::string session_id = "session_id";
  std::vector<std::string> keyIdArray = {};
  std::vector<uint32_t> statusArray = {};
  bool has_additional_usable_key = false;
  SessionKeysChangeCB session_keys_change_cb;
  CdmKeysInfo cdm_keys_info;
  bool is_key_release = true;
  media_drm_bridge_->session_keys_change_cb_ = base::BindRepeating(
      [](const std::string& session_id, bool has_additional_usable_key,
         CdmKeysInfo keys_info) {});
  media_drm_bridge_->OnSessionKeysChange(session_id, keyIdArray, statusArray,
                                         has_additional_usable_key,
                                         is_key_release);
  ASSERT_EQ(keyIdArray.size(), statusArray.size());
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionKeysChange002) {
  std::string session_id = "session_id";
  std::vector<std::string> keyIdArray = {"0", "1", "2", "3", "4", "5"};
  std::vector<uint32_t> statusArray = {0, 1, 2, 3, 4, 5};
  bool has_additional_usable_key = false;
  SessionKeysChangeCB session_keys_change_cb;
  CdmKeysInfo cdm_keys_info;
  bool is_key_release = true;
  media_drm_bridge_->session_keys_change_cb_ = base::BindRepeating(
      [](const std::string& session_id, bool has_additional_usable_key,
         CdmKeysInfo keys_info) {});
  ASSERT_NO_FATAL_FAILURE(media_drm_bridge_->OnSessionKeysChange(
      session_id, keyIdArray, statusArray, has_additional_usable_key,
      is_key_release));
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionKeysChange003) {
  std::string session_id = "session_id";
  std::vector<std::string> keyIdArray = {"0", "1", "2", "3", "4", "5"};
  std::vector<uint32_t> statusArray = {0, 1, 2, 3, 4, 5};
  bool has_additional_usable_key = false;
  SessionKeysChangeCB session_keys_change_cb;
  CdmKeysInfo cdm_keys_info;
  bool is_key_release = false;
  media_drm_bridge_->session_keys_change_cb_ = base::BindRepeating(
      [](const std::string& session_id, bool has_additional_usable_key,
         CdmKeysInfo keys_info) {});
  ASSERT_NO_FATAL_FAILURE(media_drm_bridge_->OnSessionKeysChange(
      session_id, keyIdArray, statusArray, has_additional_usable_key,
      is_key_release));
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionKeysChange004) {
  std::string session_id = "session_id";
  std::vector<std::string> keyIdArray = {"0", "1", "2", "3", "4", "5"};
  std::vector<uint32_t> statusArray = {0, 1, 2, 3, 4};
  bool has_additional_usable_key = true;
  SessionKeysChangeCB session_keys_change_cb;
  CdmKeysInfo cdm_keys_info;
  bool is_key_release = false;
  media_drm_bridge_->session_keys_change_cb_ = base::BindRepeating(
      [](const std::string& session_id, bool has_additional_usable_key,
         CdmKeysInfo keys_info) {});
  ASSERT_NO_FATAL_FAILURE(media_drm_bridge_->OnSessionKeysChange(
      session_id, keyIdArray, statusArray, has_additional_usable_key,
      is_key_release));
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionExpirationUpdate) {
  std::string session_id = "session_id";
  uint64_t expiry_time_ms = 1;
  media_drm_bridge_->session_expiration_update_cb_ = base::BindRepeating(
      [](const std::string& session_id, base::Time new_expiry_time) {});
  media_drm_bridge_->OnSessionExpirationUpdate(session_id, expiry_time_ms);
  ASSERT_NE(media_drm_bridge_->task_runner_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, GetSecurityLevel001) {
  media_drm_bridge_->GetSecurityLevel();
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, GetSecurityLevel002) {
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->GetSecurityLevel();
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, NotifyMediaCryptoReady001) {
  ASSERT_FALSE(is_run_);
  media_drm_bridge_->media_crypto_ready_cb_ = base::BindOnce(
      &OHOSMediaDrmBridgeTest::OnMediaCryptoReady, weak_factory_.GetSafeRef());
  media_drm_bridge_->NotifyMediaCryptoReady();
  ASSERT_TRUE(is_run_);
}

TEST_F(OHOSMediaDrmBridgeTest, NotifyMediaCryptoReady002) {
  ASSERT_FALSE(is_run_);
  media_drm_bridge_->media_crypto_ready_cb_ = base::BindOnce(
      &OHOSMediaDrmBridgeTest::OnMediaCryptoReady, weak_factory_.GetSafeRef());
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWiseplayUuid), std::end(kWiseplayUuid));
  media_drm_bridge_->drm_status_ =
      OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_MEDIA_KEY_SESSION_READY;
  media_drm_bridge_->NotifyMediaCryptoReady();
  ASSERT_FALSE(is_run_);
}

TEST_F(OHOSMediaDrmBridgeTest, ProcessProvisionResponse001) {
  bool success = false;
  const std::string response = "response";
  media_drm_bridge_->ProcessProvisionResponse(success, response);
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, ProcessProvisionResponse002) {
  bool success = true;
  const std::string response = "response";
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->ProcessProvisionResponse(success, response);
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, ProcessProvisionResponse003) {
  bool success = true;
  const std::string response = "response";
  media_drm_bridge_->ProcessProvisionResponse(success, response);
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnHasAdditionalUsableKey) {
  media_drm_bridge_->OnHasAdditionalUsableKey();
  ASSERT_NE(media_drm_bridge_->task_runner_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, OnProvisionRequestCallback001) {
  std::string defaultUrl = "defaultUrl";
  std::string requestData = "requestData";
  ASSERT_NO_FATAL_FAILURE(
      ohos_drm_callback_->OnProvisionRequest(defaultUrl, requestData));
}

TEST_F(OHOSMediaDrmBridgeTest, OnProvisionRequestCallback002) {
  std::string defaultUrl = "defaultUrl";
  std::string requestData = "requestData";
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(
      ohos_drm_callback_->OnProvisionRequest(defaultUrl, requestData));
}

TEST_F(OHOSMediaDrmBridgeTest, OnProvisioningCompleteCallback001) {
  bool success = true;
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnProvisioningComplete(success));
}

TEST_F(OHOSMediaDrmBridgeTest, OnProvisioningCompleteCallback002) {
  bool success = true;
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnProvisioningComplete(success));
}

TEST_F(OHOSMediaDrmBridgeTest, OnMediaKeySessionReady001) {
  void* session = nullptr;
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnMediaKeySessionReady(session));
}

TEST_F(OHOSMediaDrmBridgeTest, OnMediaKeySessionReady002) {
  void* session = nullptr;
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnMediaKeySessionReady(session));
}

TEST_F(OHOSMediaDrmBridgeTest, OnPromiseRejectedCallback001) {
  uint32_t promiseId = 0;
  std::string errorMessage = "errorMessage";
  ASSERT_NO_FATAL_FAILURE(
      ohos_drm_callback_->OnPromiseRejected(promiseId, errorMessage));
}

TEST_F(OHOSMediaDrmBridgeTest, OnPromiseRejectedCallback002) {
  uint32_t promiseId = 0;
  std::string errorMessage = "errorMessage";
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(
      ohos_drm_callback_->OnPromiseRejected(promiseId, errorMessage));
}

TEST_F(OHOSMediaDrmBridgeTest, OnPromiseResolvedCallback001) {
  uint32_t promiseId = 0;
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnPromiseResolved(promiseId));
}

TEST_F(OHOSMediaDrmBridgeTest, OnPromiseResolvedCallback002) {
  uint32_t promiseId = 0;
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnPromiseResolved(promiseId));
}

TEST_F(OHOSMediaDrmBridgeTest, OnPromiseResolvedWithSessionCallback001) {
  uint32_t promiseId = 0;
  std::string sessionId = "sessionId";
  ASSERT_NO_FATAL_FAILURE(
      ohos_drm_callback_->OnPromiseResolvedWithSession(promiseId, sessionId));
}

TEST_F(OHOSMediaDrmBridgeTest, OnPromiseResolvedWithSessionCallback002) {
  uint32_t promiseId = 0;
  std::string sessionId = "sessionId";
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(
      ohos_drm_callback_->OnPromiseResolvedWithSession(promiseId, sessionId));
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionClosedCallback001) {
  std::string sessionId = "sessionId";
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnSessionClosed(sessionId));
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionClosedCallback002) {
  std::string sessionId = "sessionId";
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnSessionClosed(sessionId));
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionExpirationUpdateCallback001) {
  std::string sessionId = "sessionId";
  uint64_t expiration_time = 1;
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnSessionExpirationUpdate(
      sessionId, expiration_time));
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionExpirationUpdateCallback002) {
  std::string sessionId = "sessionId";
  uint64_t expiration_time = 1;
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnSessionExpirationUpdate(
      sessionId, expiration_time));
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionKeysChangeCallback001) {
  std::string sessionId = "sessionId";
  std::vector<std::string> keyIdArray = {};
  std::vector<uint32_t> statusArray = {};
  bool has_additional_usable_key = true;
  bool is_key_release = true;
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnSessionKeysChange(
      sessionId, keyIdArray, statusArray, has_additional_usable_key,
      is_key_release));
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionKeysChangeCallback002) {
  std::string sessionId = "sessionId";
  std::vector<std::string> keyIdArray = {};
  std::vector<uint32_t> statusArray = {};
  bool has_additional_usable_key = true;
  bool is_key_release = true;
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnSessionKeysChange(
      sessionId, keyIdArray, statusArray, has_additional_usable_key,
      is_key_release));
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageClearInfoForKeyReleaseCallback001) {
  std::string session_id = "session_id";
  media_drm_bridge_->storage_ = nullptr;
  ASSERT_NO_FATAL_FAILURE(
      ohos_drm_callback_->OnStorageClearInfoForKeyRelease(session_id));
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageClearInfoForKeyReleaseCallback002) {
  std::string session_id = "session_id";
  media_drm_bridge_->storage_ = nullptr;
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(
      ohos_drm_callback_->OnStorageClearInfoForKeyRelease(session_id));
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageProvisionedCallback001) {
  media_drm_bridge_->storage_ = nullptr;
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnStorageProvisioned());
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageProvisionedCallback002) {
  media_drm_bridge_->storage_ = nullptr;
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnStorageProvisioned());
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageSaveInfoCallback001) {
  std::vector<uint8_t> ket_set_id = {1};
  std::string mime_type = "mime_type";
  std::string session_id = "session_id";
  int32_t key_type = 1;
  media_drm_bridge_->storage_ = nullptr;
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnStorageSaveInfo(
      ket_set_id, mime_type, session_id, key_type));
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageSaveInfoCallback002) {
  std::vector<uint8_t> ket_set_id = {1};
  std::string mime_type = "mime_type";
  std::string session_id = "session_id";
  int32_t key_type = 1;
  media_drm_bridge_->storage_ = nullptr;
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnStorageSaveInfo(
      ket_set_id, mime_type, session_id, key_type));
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageLoadInfoCallback001) {
  std::string session_id = "session_id";
  media_drm_bridge_->storage_ = nullptr;
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnStorageLoadInfo(session_id));
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageLoadInfoCallback002) {
  std::string session_id = "session_id";
  media_drm_bridge_->storage_ = nullptr;
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnStorageLoadInfo(session_id));
}

TEST_F(OHOSMediaDrmBridgeTest, SendProvisioningRequest001) {
  ASSERT_FALSE(is_run_);
  const GURL default_url("default_url");
  const std::string request_data = "request_data";
  std::unique_ptr<MockProvisionFetcher> mock_provision_fetcher =
      std::make_unique<MockProvisionFetcher>();
  EXPECT_CALL(*mock_provision_fetcher,
              Retrieve(testing::_, testing::_, testing::_))
      .Times(testing::AnyNumber());
  media_drm_bridge_->create_fetcher_cb_ =
      base::BindLambdaForTesting([&]() -> std::unique_ptr<ProvisionFetcher> {
        is_run_ = true;
        return nullptr;
      });
  media_drm_bridge_->SendProvisioningRequest(default_url, request_data);
  ASSERT_TRUE(is_run_);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, SendProvisioningRequest002) {
  ASSERT_FALSE(is_run_);
  const GURL default_url("default_url");
  const std::string request_data = "request_data";
  std::unique_ptr<MockProvisionFetcher> mock_provision_fetcher =
      std::make_unique<MockProvisionFetcher>();
  EXPECT_CALL(*mock_provision_fetcher,
              Retrieve(testing::_, testing::_, testing::_))
      .Times(testing::AnyNumber());
  media_drm_bridge_->create_fetcher_cb_ =
      base::BindLambdaForTesting([&]() -> std::unique_ptr<ProvisionFetcher> {
        is_run_ = true;
        return std::move(mock_provision_fetcher);
      });
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWiseplayUuid), std::end(kWiseplayUuid));
  media_drm_bridge_->SendProvisioningRequest(default_url, request_data);
  ASSERT_TRUE(is_run_);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, InitDrmKeySystem001) {
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  testing::internal::CaptureStderr();
  media_drm_bridge_->InitDrmKeySystem();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find("drm adapter initlalization completed."),
            std::string::npos);
}

TEST_F(OHOSMediaDrmBridgeTest, InitDrmKeySystem002) {
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWidevineUuid), std::end(kWidevineUuid));
  testing::internal::CaptureStderr();
  media_drm_bridge_->InitDrmKeySystem();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_EQ(log_output.find("Create wiseplay,"), std::string::npos);
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageClearInfoForLoadFailCallback001) {
  std::string session_id = "session_id";
  media_drm_bridge_->storage_ = nullptr;
  ASSERT_NO_FATAL_FAILURE(
      ohos_drm_callback_->OnStorageClearInfoForLoadFail(session_id));
}

TEST_F(OHOSMediaDrmBridgeTest, OnStorageClearInfoForLoadFailCallback002) {
  std::string session_id = "session_id";
  media_drm_bridge_->storage_ = nullptr;
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(
      ohos_drm_callback_->OnStorageClearInfoForLoadFail(session_id));
}

TEST_F(OHOSMediaDrmBridgeTest, OnMediaLicenseReadyCallback001) {
  bool success = true;
  media_drm_bridge_->storage_ = nullptr;
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnMediaLicenseReady(success));
}

TEST_F(OHOSMediaDrmBridgeTest, OnMediaLicenseReadyCallback002) {
  bool success = true;
  media_drm_bridge_->storage_ = nullptr;
  ohos_drm_callback_->task_runner_ = nullptr;
  ASSERT_EQ(ohos_drm_callback_->task_runner_, nullptr);
  ASSERT_NO_FATAL_FAILURE(ohos_drm_callback_->OnMediaLicenseReady(success));
}

#if BUILDFLAG(ARKWEB_ENABLE_WISEPLAY)
TEST_F(OHOSMediaDrmBridgeTest, SuspendSession001) {
  media_drm_bridge_->scheme_uuid_ = std::vector<uint8_t>();
  media_drm_bridge_->SuspendSession();
  ASSERT_NE(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_SUSPEND);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, SuspendSession002) {
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWiseplayUuid), std::end(kWiseplayUuid));
  media_drm_bridge_->SuspendSession();
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_SUSPEND);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, ResumeSession001) {
  media_drm_bridge_->scheme_uuid_ = std::vector<uint8_t>();
  media_drm_bridge_->ResumeSession();
  ASSERT_NE(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_CREATE_KEYSYSTEM);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, ResumeSession002) {
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWiseplayUuid), std::end(kWiseplayUuid));
  media_drm_bridge_->ResumeSession();
  ASSERT_NE(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_CREATE_KEYSYSTEM);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, ResumeSession003) {
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWiseplayUuid), std::end(kWiseplayUuid));
  media_drm_bridge_->drm_status_ =
      OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_SUSPEND_RELEASE_RESOURCE;
  media_drm_bridge_->ResumeSession();
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_CREATE_KEYSYSTEM);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, ReleaseInnerResource001) {
  media_drm_bridge_->scheme_uuid_ = std::vector<uint8_t>();
  media_drm_bridge_->ReleaseInnerResource();
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_DEFAULT);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, ReleaseInnerResource002) {
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWiseplayUuid), std::end(kWiseplayUuid));
  media_drm_bridge_->ReleaseInnerResource();
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_DEFAULT);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, ReleaseInnerResource003) {
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWiseplayUuid), std::end(kWiseplayUuid));
  media_drm_bridge_->drm_status_ =
      OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_SUSPEND;
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  media_drm_bridge_->ReleaseInnerResource();
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_SUSPEND_RELEASE_RESOURCE);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, ReleaseInnerResource004) {
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWiseplayUuid), std::end(kWiseplayUuid));
  media_drm_bridge_->drm_status_ =
      OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_SUSPEND;
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->ReleaseInnerResource();
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_SUSPEND_RELEASE_RESOURCE);
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, SetOHOSMediaCryptoAndLicenseReadyCB001) {
  ASSERT_FALSE(is_run_);
  MockOHOSMediaCryptoContext::OHOSMediaCryptoReadyCB media_crypto_ready_cb =
      base::BindOnce(&OHOSMediaDrmBridgeTest::OnMediaCryptoReady,
                     weak_factory_.GetSafeRef());
  media_drm_bridge_->ohos_media_key_session_ = nullptr;
  media_drm_bridge_->SetOHOSMediaCryptoAndLicenseReadyCB(
      std::move(media_crypto_ready_cb));
  ASSERT_FALSE(is_run_);
}

TEST_F(OHOSMediaDrmBridgeTest, SetOHOSMediaCryptoAndLicenseReadyCB002) {
  ASSERT_FALSE(is_run_);
  MockOHOSMediaCryptoContext::OHOSMediaCryptoReadyCB media_crypto_ready_cb =
      base::BindOnce(&OHOSMediaDrmBridgeTest::OnMediaCryptoReady,
                     weak_factory_.GetSafeRef());
  media_drm_bridge_->ohos_media_key_session_ = reinterpret_cast<void*>(0x1234);
  media_drm_bridge_->is_license_ready_ = false;
  media_drm_bridge_->SetOHOSMediaCryptoAndLicenseReadyCB(
      std::move(media_crypto_ready_cb));
  ASSERT_FALSE(is_run_);
}

TEST_F(OHOSMediaDrmBridgeTest, SetOHOSMediaCryptoAndLicenseReadyCB003) {
  ASSERT_FALSE(is_run_);
  MockOHOSMediaCryptoContext::OHOSMediaCryptoReadyCB media_crypto_ready_cb =
      base::BindOnce(&OHOSMediaDrmBridgeTest::OnMediaCryptoReady,
                     weak_factory_.GetSafeRef());
  media_drm_bridge_->ohos_media_key_session_ = reinterpret_cast<void*>(0x1234);
  media_drm_bridge_->is_license_ready_ = true;
  media_drm_bridge_->drm_status_ =
      OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_LICENSE_READY;
  media_drm_bridge_->SetOHOSMediaCryptoAndLicenseReadyCB(
      std::move(media_crypto_ready_cb));
  ASSERT_TRUE(is_run_);
}

TEST_F(OHOSMediaDrmBridgeTest, SetOHOSMediaCryptoAndLicenseReadyCB004) {
  ASSERT_FALSE(is_run_);
  MockOHOSMediaCryptoContext::OHOSMediaCryptoReadyCB media_crypto_ready_cb =
      base::BindOnce(&OHOSMediaDrmBridgeTest::OnMediaCryptoReady,
                     weak_factory_.GetSafeRef());
  media_drm_bridge_->ohos_media_key_session_ = reinterpret_cast<void*>(0x1234);
  media_drm_bridge_->is_license_ready_ = true;
  media_drm_bridge_->drm_status_ =
      OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_LOAD_SESSION;
  media_drm_bridge_->SetOHOSMediaCryptoAndLicenseReadyCB(
      std::move(media_crypto_ready_cb));
  ASSERT_FALSE(is_run_);
}

TEST_F(OHOSMediaDrmBridgeTest, OnMediaLicenseReady001) {
  ASSERT_FALSE(is_run_);
  bool success = true;
  media_drm_bridge_->ohos_media_key_session_ = reinterpret_cast<void*>(0x1234);
  media_drm_bridge_->media_crypto_and_license_ready_cb_ = base::BindOnce(
      &OHOSMediaDrmBridgeTest::OnMediaCryptoReady, weak_factory_.GetSafeRef());
  media_drm_bridge_->OnMediaLicenseReady(success);
  ASSERT_TRUE(is_run_);
}

TEST_F(OHOSMediaDrmBridgeTest, OnMediaLicenseReady002) {
  bool success = true;
  media_drm_bridge_->drm_status_ =
      OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_GENERATE_REQUEST;
  media_drm_bridge_->OnMediaLicenseReady(success);
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_LICENSE_READY);
}

TEST_F(OHOSMediaDrmBridgeTest, OnMediaLicenseReady003) {
  bool success = true;
  media_drm_bridge_->drm_status_ =
      OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_LOAD_SESSION;
  media_drm_bridge_->OnMediaLicenseReady(success);
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_LICENSE_READY);
}

TEST_F(OHOSMediaDrmBridgeTest, ResumeMediaLicense001) {
  testing::internal::CaptureStderr();
  media_drm_bridge_->ResumeMediaLicense();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find("drm adapter or properties is nullptr."),
            std::string::npos);
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  ASSERT_EQ(media_drm_bridge_->properties_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest, ResumeMediaLicense002) {
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  testing::internal::CaptureStderr();
  media_drm_bridge_->ResumeMediaLicense();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find("drm adapter or properties is nullptr."),
            std::string::npos);
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
}

TEST_F(OHOSMediaDrmBridgeTest,
       ResumeMediaLicense003) {
  std::string session_id = "test_session_id";
  uint32_t promise_id = 100;
  media_drm_bridge_->properties_ =
      std::make_unique<DrmProperties>(session_id, promise_id);
  media_drm_bridge_->is_license_ready_ = true;
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  ASSERT_NE(media_drm_bridge_->properties_, nullptr);
 
  media_drm_bridge_->ResumeMediaLicense();
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_LOAD_SESSION);
  media_drm_bridge_.reset();
}
 
TEST_F(OHOSMediaDrmBridgeTest,
       ResumeMediaLicense004) {
  std::string session_id = "test_session_id";
  uint32_t promise_id = 100;
  media_drm_bridge_->properties_ =
      std::make_unique<DrmProperties>(session_id, promise_id);
  media_drm_bridge_->is_license_ready_ = false;
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  ASSERT_NE(media_drm_bridge_->properties_, nullptr);
 
  media_drm_bridge_->ResumeMediaLicense();
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_GENERATE_REQUEST);
  media_drm_bridge_.reset();
}
 
TEST_F(OHOSMediaDrmBridgeTest,
       ResumeMediaLicense005) {
  std::string session_id = "test_session_id";
  std::string mime_type = "video/mp4";
  uint32_t key_type = 1;
  uint32_t promise_id = 100;
  std::vector<uint8_t> init_data = {0x01, 0x02, 0x03};
  media_drm_bridge_->properties_ = std::make_unique<DrmProperties>(
      session_id, mime_type, key_type, promise_id, false, init_data);
  media_drm_bridge_->is_license_ready_ = true;
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  ASSERT_NE(media_drm_bridge_->properties_, nullptr);
  ASSERT_FALSE(media_drm_bridge_->properties_->persistent_license());
 
  media_drm_bridge_->ResumeMediaLicense();
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_GENERATE_REQUEST);
  media_drm_bridge_.reset();
}
 
TEST_F(OHOSMediaDrmBridgeTest,
       ResumeMediaLicense006) {
  std::string session_id = "test_session_id";
  std::string mime_type = "video/mp4";
  uint32_t key_type = 1;
  uint32_t promise_id = 100;
  std::vector<uint8_t> init_data = {0x01, 0x02, 0x03};
  media_drm_bridge_->properties_ = std::make_unique<DrmProperties>(
      session_id, mime_type, key_type, promise_id, false, init_data);
  media_drm_bridge_->is_license_ready_ = false;
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  ASSERT_NE(media_drm_bridge_->properties_, nullptr);
  ASSERT_FALSE(media_drm_bridge_->properties_->persistent_license());
 
  media_drm_bridge_->ResumeMediaLicense();
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_GENERATE_REQUEST);
  media_drm_bridge_.reset();
}
 
TEST_F(OHOSMediaDrmBridgeTest,
       ResumeMediaLicense007) {
  std::string session_id = "test_session_id";
  std::string mime_type = "video/mp4";
  uint32_t key_type = 1;
  uint32_t promise_id = 200;
  std::vector<uint8_t> init_data = {0x01, 0x02, 0x03, 0x04};
  media_drm_bridge_->properties_ = std::make_unique<DrmProperties>(
      session_id, mime_type, key_type, promise_id, true, init_data);
  media_drm_bridge_->is_license_ready_ = true;
  ASSERT_NE(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  ASSERT_NE(media_drm_bridge_->properties_, nullptr);
  ASSERT_TRUE(media_drm_bridge_->properties_->persistent_license());
 
  media_drm_bridge_->ResumeMediaLicense();
  ASSERT_EQ(media_drm_bridge_->drm_status_,
            OHOSMediaDrmBridge::DrmStatus::DRM_STATUS_RESUME_LOAD_SESSION);
  media_drm_bridge_.reset();
}
#endif

TEST_F(OHOSMediaDrmBridgeTest, IsKeySystemSupportedWithTypeImpl_001) {
  const std::string key_system01 = "invalid.key.system";
  const std::string container_mime_type = "video/mp4";
  auto result = OHOSMediaDrmBridge::IsKeySystemSupportedWithType(
      key_system01, container_mime_type);
  EXPECT_FALSE(result);
}

TEST_F(OHOSMediaDrmBridgeTest, IsKeySystemSupportedWithTypeImpl_002) {
  const std::string key_system = "com.widevine.alpha";
  const std::string container_mime_type = "";
  auto result = OHOSMediaDrmBridge::IsKeySystemSupported(key_system);
  EXPECT_FALSE(result);
}

TEST_F(OHOSMediaDrmBridgeTest, IsKeySystemSupportedWithTypeImpl_003) {
  const std::string key_system = "com.widevine.alpha";
  const std::string container_mime_type = "audio/mp4";
  auto result = OHOSMediaDrmBridge::IsKeySystemSupportedWithType(
      key_system, container_mime_type);
  EXPECT_FALSE(result);
}

TEST_F(OHOSMediaDrmBridgeTest, IsKeySystemSupportedWithTypeImpl_004) {
  const std::string key_system = "com.test.invalid";
  auto result = OHOSMediaDrmBridge::IsKeySystemSupported(key_system);
  EXPECT_FALSE(result);
}

TEST_F(OHOSMediaDrmBridgeTest, CreateSessionAndGenerateRequest004) {
  media::EmeInitDataType init_data_type = media::EmeInitDataType::WEBM;
  std::vector<uint8_t> init_data = {0x00, 0x01, 0x02, 0x03};
  CdmSessionType session_type = CdmSessionType::kPersistentLicense;
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  auto media_drm_bridge_client = std::make_unique<OHOSMediaDrmBridgeClient>();
  SetMediaDrmBridgeClient(media_drm_bridge_client.get());
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->CreateSessionAndGenerateRequest(
      session_type, init_data_type, init_data, std::move(mock_promise));
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, CreateSessionAndGenerateRequest005) {
  media::EmeInitDataType init_data_type = media::EmeInitDataType::WEBM;
  std::vector<uint8_t> init_data = {0x00, 0x01, 0x02, 0x03};
  CdmSessionType session_type = CdmSessionType::kTemporary;
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  auto media_drm_bridge_client = std::make_unique<OHOSMediaDrmBridgeClient>();
  SetMediaDrmBridgeClient(media_drm_bridge_client.get());
  media_drm_bridge_->CreateSessionAndGenerateRequest(
      session_type, init_data_type, init_data, std::move(mock_promise));
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, CreateSessionAndGenerateRequest006) {
  media::EmeInitDataType init_data_type = media::EmeInitDataType::WEBM;
  std::vector<uint8_t> init_data = {0x00, 0x01, 0x02, 0x03};
  CdmSessionType session_type = CdmSessionType::kTemporary;
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  auto media_drm_bridge_client = std::make_unique<OHOSMediaDrmBridgeClient>();
  SetMediaDrmBridgeClient(media_drm_bridge_client.get());
  media_drm_bridge_->CreateSessionAndGenerateRequest(
      session_type, init_data_type, init_data, std::move(mock_promise));
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, CreateSessionAndGenerateRequest007) {
  media::EmeInitDataType init_data_type = media::EmeInitDataType::WEBM;
  std::vector<uint8_t> init_data;
  CdmSessionType session_type = CdmSessionType::kTemporary;
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  auto media_drm_bridge_client = std::make_unique<OHOSMediaDrmBridgeClient>();
  SetMediaDrmBridgeClient(media_drm_bridge_client.get());
  media_drm_bridge_->CreateSessionAndGenerateRequest(
      session_type, init_data_type, init_data, std::move(mock_promise));
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, CreateSessionAndGenerateRequest008) {
  media::EmeInitDataType init_data_type = media::EmeInitDataType::WEBM;
  std::vector<uint8_t> init_data = {0x00, 0x01, 0x02, 0x03};
  CdmSessionType session_type = CdmSessionType::kTemporary;
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  EXPECT_CALL(*mock_promise, reject(testing::_, testing::_, testing::_))
      .Times(1);
  SetMediaDrmBridgeClient(nullptr);
  media_drm_bridge_->CreateSessionAndGenerateRequest(
      session_type, init_data_type, init_data, std::move(mock_promise));
  media_drm_bridge_.reset();
}

// ---- Phase 2 — additional branch coverage ----

// Full mock of the DrmAdapter interface so adapter-return-value branches can
// be driven deterministically (the real adapter created by OhosAdapterHelper
// is a black box in the unit-test environment).
class MockDrmAdapter : public OHOS::NWeb::DrmAdapter {
 public:
  MOCK_METHOD(bool, IsSupported, (const std::string& name), (override));
  MOCK_METHOD(bool,
              IsSupported2,
              (const std::string& name, const std::string& mimeType),
              (override));
  MOCK_METHOD(bool,
              IsSupported3,
              (const std::string& name,
               const std::string& mimeType,
               int32_t level),
              (override));
  MOCK_METHOD(std::vector<uint8_t>,
              GetUUID,
              (const std::string& name),
              (override));
  MOCK_METHOD(void, StorageProvisionedResult, (bool result), (override));
  MOCK_METHOD(void,
              StorageSaveInfoResult,
              (bool result, int32_t type),
              (override));
  MOCK_METHOD(void,
              StorageLoadInfoResult,
              (const std::string& sessionId,
               const std::vector<uint8_t>& keySetId,
               const std::string& mimeType,
               uint32_t keyType),
              (override));
  MOCK_METHOD(void,
              StorageClearInfoResult,
              (bool result, int32_t type),
              (override));
  MOCK_METHOD(int32_t, ReleaseMediaKeySystem, (), (override));
  MOCK_METHOD(int32_t, ReleaseMediaKeySession, (), (override));
  MOCK_METHOD(int32_t,
              CreateKeySystem,
              (const std::string& name,
               const std::string& origin,
               int32_t securityLevel),
              (override));
  MOCK_METHOD(int32_t,
              SetConfigurationString,
              (const std::string& configName, const std::string& value),
              (override));
  MOCK_METHOD(int32_t,
              GetConfigurationString,
              (const std::string& configName, char* value, int32_t valueLen),
              (override));
  MOCK_METHOD(int32_t,
              SetConfigurationByteArray,
              (const std::string& configName,
               const uint8_t* value,
               int32_t valueLen),
              (override));
  MOCK_METHOD(int32_t,
              GetConfigurationByteArray,
              (const std::string& configName,
               uint8_t* value,
               int32_t* valueLen),
              (override));
  MOCK_METHOD(int32_t,
              GetMaxContentProtectionLevel,
              (int32_t & level),
              (override));
  MOCK_METHOD(int32_t,
              ProcessKeySystemResponse,
              (const std::string& response, bool isResponseReceived),
              (override));
  MOCK_METHOD(int32_t,
              GetCertificateStatus,
              (int32_t & certStatus),
              (override));
  MOCK_METHOD(int32_t,
              RegistDrmCallback,
              (std::shared_ptr<OHOS::NWeb::DrmCallbackAdapter> callbackAdapter),
              (override));
  MOCK_METHOD(int32_t,
              UpdateSession,
              (uint32_t promiseId,
               const std::string& sessionId,
               std::vector<uint8_t> response),
              (override));
  MOCK_METHOD(int32_t,
              CloseSession,
              (uint32_t promiseId, const std::string& sessionId),
              (override));
  MOCK_METHOD(int32_t,
              RemoveSession,
              (uint32_t promiseId, const std::string& sessionId),
              (override));
  MOCK_METHOD(int32_t,
              LoadSession,
              (uint32_t promiseId, const std::string& sessionId),
              (override));
  MOCK_METHOD(int32_t, ClearMediaKeys, (), (override));
  MOCK_METHOD(int32_t, GetSecurityLevel, (), (override));
  MOCK_METHOD(int32_t,
              RequireSecureDecoderModule,
              (const std::string& mimeType, bool& status),
              (override));
  MOCK_METHOD(int32_t,
              GenerateMediaKeyRequest,
              (const std::string& sessionId,
               int32_t type,
               int32_t initDataLen,
               const std::vector<uint8_t>& initData,
               const std::string& mimeType,
               uint32_t promiseId),
              (override));
};

// GetMessageType: MEDIA_KEY_REQUEST_TYPE_NONE (4) and _UPDATE (5) both hit the
// default arm and map to LICENSE_REQUEST.
TEST_F(OHOSMediaDrmBridgeTest, OnSessionMessage005) {
  std::string sessionId = "sessionId";
  int32_t type = 4;
  std::vector<uint8_t> message = {0x01};
  media_drm_bridge_->session_message_cb_ = base::BindRepeating(
      [](const std::string& session_id, CdmMessageType message_type,
         const std::vector<uint8_t>& message) {});
  ASSERT_NO_FATAL_FAILURE(
      media_drm_bridge_->OnSessionMessage(sessionId, type, message));
  media_drm_bridge_.reset();
}

TEST_F(OHOSMediaDrmBridgeTest, OnSessionMessage006) {
  std::string sessionId = "sessionId";
  int32_t type = 5;
  std::vector<uint8_t> message = {0x01};
  media_drm_bridge_->session_message_cb_ = base::BindRepeating(
      [](const std::string& session_id, CdmMessageType message_type,
         const std::vector<uint8_t>& message) {});
  ASSERT_NO_FATAL_FAILURE(
      media_drm_bridge_->OnSessionMessage(sessionId, type, message));
  media_drm_bridge_.reset();
}

// OnSessionKeysChange: status > KEY_STATUS_USABLE_IN_FUTURE is skipped
// (invalid key status continue branch).
TEST_F(OHOSMediaDrmBridgeTest, OnSessionKeysChange005) {
  std::string session_id = "session_id";
  std::vector<std::string> keyIdArray = {"00", "11"};
  std::vector<uint32_t> statusArray = {6, 42};
  size_t reported_keys = 1;  // sentinel
  size_t* keys_out = &reported_keys;
  media_drm_bridge_->session_keys_change_cb_ = base::BindRepeating(
      [](size_t* keys_out, const std::string& session_id,
         bool has_additional_usable_key,
         CdmKeysInfo keys_info) { *keys_out = keys_info.size(); },
      keys_out);
  auto* runner = static_cast<base::TestSimpleTaskRunner*>(
      media_drm_bridge_->task_runner_.get());
  ASSERT_NO_FATAL_FAILURE(media_drm_bridge_->OnSessionKeysChange(
      session_id, keyIdArray, statusArray, false, false));
  runner->RunPendingTasks();
  EXPECT_EQ(reported_keys, 0u);
}

// SetServerCertificate: adapter returns success -> promise resolves.
TEST_F(OHOSMediaDrmBridgeTest, SetServerCertificate_MockResolve) {
  auto mock_adapter = std::make_unique<testing::NiceMock<MockDrmAdapter>>();
  EXPECT_CALL(*mock_adapter,
              SetConfigurationByteArray(testing::_, testing::_, testing::_))
      .WillOnce(testing::Return(0));
  testing::NiceMock<MockDrmAdapter>* adapter_ptr = mock_adapter.get();
  media_drm_bridge_->ohos_drm_adapter_ = std::move(mock_adapter);
  std::unique_ptr<MockSimpleCdmPromise> mock_promise =
      std::make_unique<MockSimpleCdmPromise>();
  EXPECT_CALL(*mock_promise, resolve()).Times(1);
  std::vector<uint8_t> certificate = {0x00, 0x01, 0x02, 0x03};
  media_drm_bridge_->SetServerCertificate(certificate, std::move(mock_promise));
  ASSERT_NE(adapter_ptr, nullptr);
  media_drm_bridge_.reset();
}

// GetSecurityLevel: adapter reports an in-range level (L1) -> mapped.
TEST_F(OHOSMediaDrmBridgeTest, GetSecurityLevel_MockLevel1) {
  auto mock_adapter = std::make_unique<testing::NiceMock<MockDrmAdapter>>();
  EXPECT_CALL(*mock_adapter, GetSecurityLevel()).WillOnce(testing::Return(1));
  media_drm_bridge_->ohos_drm_adapter_ = std::move(mock_adapter);
  EXPECT_EQ(media_drm_bridge_->GetSecurityLevel(),
            OHOSMediaDrmBridge::SecurityLevel::SECURITY_LEVEL_1);
  media_drm_bridge_.reset();
}

// GetSecurityLevel: adapter reports an out-of-range level -> DEFAULT kept.
TEST_F(OHOSMediaDrmBridgeTest, GetSecurityLevel_MockOutOfRange) {
  auto mock_adapter = std::make_unique<testing::NiceMock<MockDrmAdapter>>();
  EXPECT_CALL(*mock_adapter, GetSecurityLevel()).WillOnce(testing::Return(99));
  media_drm_bridge_->ohos_drm_adapter_ = std::move(mock_adapter);
  EXPECT_EQ(media_drm_bridge_->GetSecurityLevel(),
            OHOSMediaDrmBridge::SecurityLevel::SECURITY_LEVEL_DEFAULT);
  media_drm_bridge_.reset();
}

#if BUILDFLAG(ARKWEB_ENABLE_WISEPLAY)
// IsSecureCodecRequired: Wiseplay UUID + adapter security level L1 -> true;
// also covers the Wiseplay arm of the uuid equality chain.
TEST_F(OHOSMediaDrmBridgeTest, IsSecureCodecRequired_Wiseplay) {
  auto mock_adapter = std::make_unique<testing::NiceMock<MockDrmAdapter>>();
  EXPECT_CALL(*mock_adapter, GetSecurityLevel())
      .WillRepeatedly(testing::Return(1));
  media_drm_bridge_->ohos_drm_adapter_ = std::move(mock_adapter);
  media_drm_bridge_->scheme_uuid_ =
      std::vector<uint8_t>(std::begin(kWiseplayUuid), std::end(kWiseplayUuid));
  EXPECT_TRUE(media_drm_bridge_->IsSecureCodecRequired());
  media_drm_bridge_.reset();
}
#endif

// IsSecureCodecRequired: non-Widevine/non-Wiseplay UUID -> final false.
TEST_F(OHOSMediaDrmBridgeTest, IsSecureCodecRequired_UnknownUuid) {
  media_drm_bridge_->scheme_uuid_ = {0x10, 0x31};
  EXPECT_FALSE(media_drm_bridge_->IsSecureCodecRequired());
}

// CreateSessionAndGenerateRequest: unsupported session type hits the
// ConvertCdmSessionType default arm (warning + ONLINE) and no adapter call.
TEST_F(OHOSMediaDrmBridgeTest, CreateSessionAndGenerateRequest_UnknownSession) {
  media::EmeInitDataType init_data_type = media::EmeInitDataType::WEBM;
  std::vector<uint8_t> init_data = {0x00, 0x01, 0x02, 0x03};
  CdmSessionType session_type = static_cast<CdmSessionType>(42);
  std::unique_ptr<MockNewSessionCdmPromise> mock_promise =
      std::make_unique<MockNewSessionCdmPromise>();
  SetMediaDrmBridgeClient(nullptr);
  media_drm_bridge_->ohos_drm_adapter_ = nullptr;
  media_drm_bridge_->CreateSessionAndGenerateRequest(
      session_type, init_data_type, init_data, std::move(mock_promise));
  ASSERT_EQ(media_drm_bridge_->ohos_drm_adapter_, nullptr);
  media_drm_bridge_.reset();
}

// OnStorageLoadInfoResult: key_type outside the MediaDrmKeyType enum hits the
// ConvertMediaDrmKeyType default arm (warning + ONLINE) — driven through a
// mock adapter so no real DRM stack is touched.
TEST_F(OHOSMediaDrmBridgeTest, OnStorageLoadInfoResult_DefaultKeyType) {
  auto mock_adapter = std::make_unique<testing::NiceMock<MockDrmAdapter>>();
  EXPECT_CALL(*mock_adapter, StorageLoadInfoResult(testing::_, testing::_,
                                                   testing::_, testing::_))
      .Times(1);
  media_drm_bridge_->ohos_drm_adapter_ = std::move(mock_adapter);
  std::vector<uint8_t> ket_set_id = {1};
  ASSERT_NO_FATAL_FAILURE(media_drm_bridge_->OnStorageLoadInfoResult(
      "session_id", ket_set_id, "mime_type", 42));
  media_drm_bridge_.reset();
}

// OnSessionKeysChange: has_additional_usable_key true also posts
// OnHasAdditionalUsableKey; both keys converted (USABLE / USABLE_IN_FUTURE).
TEST_F(OHOSMediaDrmBridgeTest, OnSessionKeysChange006) {
  std::string session_id = "session_id";
  std::vector<std::string> keyIdArray = {"de", "ad"};
  std::vector<uint32_t> statusArray = {0, 5};
  size_t reported_keys = 0;
  size_t* keys_out = &reported_keys;
  media_drm_bridge_->session_keys_change_cb_ = base::BindRepeating(
      [](size_t* keys_out, const std::string& session_id,
         bool has_additional_usable_key,
         CdmKeysInfo keys_info) { *keys_out = keys_info.size(); },
      keys_out);
  auto* runner = static_cast<base::TestSimpleTaskRunner*>(
      media_drm_bridge_->task_runner_.get());
  ASSERT_NO_FATAL_FAILURE(media_drm_bridge_->OnSessionKeysChange(
      session_id, keyIdArray, statusArray, true, false));
  runner->RunPendingTasks();
  EXPECT_EQ(reported_keys, 2u);
}
}  // namespace media
