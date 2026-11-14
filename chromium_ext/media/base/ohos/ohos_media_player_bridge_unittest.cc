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

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/test/task_environment.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#define private public
#define protected public
#include "ohos_media_player_bridge.h"
#undef protected
#undef private

using namespace media;
using namespace testing;
using namespace OHOS::NWeb;
using namespace base;

static constexpr int DEFAULT_VALUE = -1;
static constexpr int DEFAULT_VALUE_ONE = 1;
static constexpr int DEFAULT_VALUE_TWO = 2;

class MockGURL : public GURL {
 public:
  MOCK_METHOD(bool, SchemeIsBlob, (), (const override));
  MOCK_METHOD(bool, SchemeIsFile, (), (const override));
  MOCK_METHOD(std::string, GetContent, (), (const override));
};

class MockClient : public OHOSMediaPlayerBridge::Client {
 public:
  virtual ~MockClient() {}
  MOCK_METHOD(void,
              OnFrameAvailable,
              (int, uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t),
              (override));
  MOCK_METHOD(void, OnMediaDurationChanged, (base::TimeDelta), (override));
  MOCK_METHOD(void, OnPlaybackComplete, (), (override));
  MOCK_METHOD(void, OnError, (int), (override));
  MOCK_METHOD(void, OnVideoSizeChanged, (int, int), (override));
  MOCK_METHOD(void, OnPlayerInterruptEvent, (int32_t), (override));
  MOCK_METHOD(void, OnAudioStateChanged, (bool), (override));
  MOCK_METHOD(void, OnPlayerSeekBack, (base::TimeDelta), (override));
  MOCK_METHOD(OHOSMediaResourceGetter*, GetMediaResourceGetter, (), (override));
};

class MockPlayerAdapter : public PlayerAdapter {
 public:
  MOCK_METHOD(int32_t,
              SetPlayerCallback,
              (std::shared_ptr<PlayerCallbackAdapter> callbackAdapter),
              (override));
  MOCK_METHOD(int32_t, SetSource, (const std::string& url), (override));
  MOCK_METHOD(int32_t,
              SetSource,
              (int32_t fd, int64_t offset, int64_t size),
              (override));
  MOCK_METHOD(int32_t,
              SetVideoSurface,
              (std::shared_ptr<IConsumerSurfaceAdapter> cSurfaceAdapter),
              (override));
  MOCK_METHOD(int32_t,
              SetVolume,
              (float leftVolume, float rightVolume),
              (override));
  MOCK_METHOD(int32_t,
              Seek,
              (int32_t mSeconds, PlayerSeekMode mode),
              (override));
  MOCK_METHOD(int32_t, Play, (), (override));
  MOCK_METHOD(int32_t, Pause, (), (override));
  MOCK_METHOD(int32_t, PrepareAsync, (), (override));
  MOCK_METHOD(int32_t, GetCurrentTime, (int32_t & currentTime), (override));
  MOCK_METHOD(int32_t, GetDuration, (int32_t & duration), (override));
  MOCK_METHOD(int32_t, SetPlaybackSpeed, (PlaybackRateMode mode), (override));
  MOCK_METHOD(int32_t, SetVideoSurfaceNew, (void* native_window), (override));
  using HeaderType = std::map<std::string, std::string>;
  MOCK_METHOD(int32_t,
              SetMediaSourceHeader,
              (const std::string& url, const HeaderType& header),
              (override));
  MOCK_METHOD(int32_t,
              SetMediaSourceHeaderForHls,
              (const std::string& url,
               const HeaderType& header,
               std::shared_ptr<OHOS::NWeb::MediaSourceDataHandler> handler),
              (override));
};

class MockSurfaceBufferAdapter : public SurfaceBufferAdapter {
 public:
  MOCK_METHOD(int32_t, GetFileDescriptor, (), (override));
  MOCK_METHOD(int32_t, GetWidth, (), (override));
  MOCK_METHOD(int32_t, GetHeight, (), (override));
  MOCK_METHOD(int32_t, GetStride, (), (override));
  MOCK_METHOD(int32_t, GetFormat, (), (override));
  MOCK_METHOD(uint32_t, GetSize, (), (override));
  MOCK_METHOD(void*, GetVirAddr, (), (override));
};

class MockIConsumerSurfaceAdapter : public IConsumerSurfaceAdapter {
 public:
  MOCK_METHOD(int32_t,
              RegisterConsumerListener,
              (std::shared_ptr<IBufferConsumerListenerAdapter> listener),
              (override));
  MOCK_METHOD(int32_t,
              ReleaseBuffer,
              (std::shared_ptr<SurfaceBufferAdapter> buffer, int32_t fence),
              (override));
  MOCK_METHOD(int32_t,
              SetUserData,
              (const std::string& key, const std::string& val),
              (override));
  MOCK_METHOD(int32_t, SetQueueSize, (uint32_t queueSize), (override));
};

// Client mock that also exercises the HLS-proxy virtuals from
// OHOSMediaPlayerBridge::Client.
class MockClientHls : public MockClient {
 public:
  MOCK_METHOD(scoped_refptr<network::SharedURLLoaderFactory>,
              GetURLLoaderFactory,
              (),
              (override));
  MOCK_METHOD(media::DevToolsNetworkEventSink*,
              GetDevToolsNetworkEventSink,
              (),
              (override));
  MOCK_METHOD(void, OnProxyDownloadTaintChanged, (bool tainted), (override));
};

class MockMediaResourceGetter : public OHOSMediaResourceGetter {
 public:
  MOCK_METHOD(void,
              GetAuthCredentials,
              (const GURL& url, GetAuthCredentialsCB callback),
              (override));
  MOCK_METHOD(void,
              GetCookies,
              (const GURL& url,
               const net::SiteForCookies& site_for_cookies,
               const url::Origin& top_frame_origin,
               net::StorageAccessApiStatus storage_access_api_status,
               GetCookieCB callback),
              (override));
};

constexpr int player_init_ok = 0;
constexpr int milliseconds = 1000;
constexpr base::TimeDelta time_delta = base::Milliseconds(milliseconds);

class OHOSMediaPlayerBridgeTests : public ::testing::Test {
 public:
  void SetUp() override {
    gurl_ = std::make_unique<GURL>("http://example.com");
    mock_client_ = std::make_unique<MockClient>();

    bridge = new OHOSMediaPlayerBridge(
        *gurl_.get(), site_for_cookies, top_frame_origin, user_agent,
        storage_access_api_status_, hide_url_log, mock_client_.get(),
        allow_credentials, is_hls, headers, grantMediaFileAccessDirs);
  }

  void TearDown() override {
    delete bridge;
    bridge = nullptr;
    mock_client_.reset();
    gurl_.reset();
  }

  OHOSMediaPlayerBridge* bridge;
  net::SiteForCookies site_for_cookies;
  url::Origin top_frame_origin;
  std::string user_agent{"test"};
  net::StorageAccessApiStatus storage_access_api_status_ =
      net::StorageAccessApiStatus::kAccessViaAPI;
  bool hide_url_log = false;
  bool allow_credentials = true;
  bool is_hls = false;
  base::flat_map<std::string, std::string> headers;
  std::vector<std::string> grantMediaFileAccessDirs;
  std::unique_ptr<MockClient> mock_client_;
  std::unique_ptr<GURL> gurl_;
  base::test::SingleThreadTaskEnvironment task_environment_{
      base::test::TaskEnvironment::TimeSource::MOCK_TIME};
};

TEST_F(OHOSMediaPlayerBridgeTests, Create) {
  std::vector<std::string> newDirs = {"test"};
  auto bridge_ = new OHOSMediaPlayerBridge(
      *gurl_.get(), site_for_cookies, top_frame_origin, user_agent,
      storage_access_api_status_, hide_url_log, mock_client_.get(),
      allow_credentials, is_hls, headers, newDirs);
  EXPECT_NE(bridge_, nullptr);
  delete bridge_;
  bridge_ = nullptr;
}

TEST_F(OHOSMediaPlayerBridgeTests, Initialize_001) {
  MockGURL url;
  bridge->url_ = url;
  EXPECT_CALL(url, SchemeIsBlob()).WillRepeatedly(Return(false));
  EXPECT_CALL(*mock_client_, GetMediaResourceGetter())
      .WillOnce(Return(nullptr));
  int32_t result = bridge->Initialize();
  task_environment_.RunUntilIdle();
  EXPECT_EQ(result, player_init_ok);
}

TEST_F(OHOSMediaPlayerBridgeTests, Initialize_002) {
  MockGURL url;
  bridge->url_ = url;
  EXPECT_CALL(url, SchemeIsBlob()).WillRepeatedly(Return(false));
  bridge->allow_credentials_ = false;
  int32_t result = bridge->Initialize();
  task_environment_.RunUntilIdle();
  EXPECT_EQ(result, player_init_ok);
}

TEST_F(OHOSMediaPlayerBridgeTests, Initialize_003) {
  MockGURL url;
  bridge->url_ = url;
  EXPECT_CALL(url, SchemeIsBlob()).WillRepeatedly(Return(false));
  bridge->client_ = nullptr;
  int32_t result = bridge->Initialize();
  task_environment_.RunUntilIdle();
  EXPECT_EQ(result, player_init_ok);
}

TEST_F(OHOSMediaPlayerBridgeTests, Initialize_004) {
  MockGURL url;
  bridge->url_ = url;
  EXPECT_CALL(url, SchemeIsBlob()).WillRepeatedly(Return(false));
  auto mock_resource_getter_ = new MockMediaResourceGetter();
  EXPECT_CALL(*mock_resource_getter_, GetCookies(_, _, _, _, _)).Times(1);
  EXPECT_CALL(*mock_client_, GetMediaResourceGetter())
      .WillOnce(Return(mock_resource_getter_));
  int32_t result = bridge->Initialize();
  task_environment_.RunUntilIdle();
  EXPECT_EQ(result, player_init_ok);
  EXPECT_TRUE(bridge->pending_retrieve_cookies_);
  delete mock_resource_getter_;
  mock_resource_getter_ = nullptr;
}

TEST_F(OHOSMediaPlayerBridgeTests, OnCookiesRetrieved_001) {
  std::string cookies = "test";
  bridge->client_ = nullptr;
  bridge->OnCookiesRetrieved(cookies);
  EXPECT_EQ(bridge->cookies_, cookies);
  EXPECT_FALSE(bridge->pending_retrieve_cookies_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnCookiesRetrieved_002) {
  std::string cookies = "test";
  EXPECT_CALL(*mock_client_, GetMediaResourceGetter())
      .WillOnce(Return(nullptr));
  bridge->OnCookiesRetrieved(cookies);
  EXPECT_EQ(bridge->cookies_, cookies);
  EXPECT_FALSE(bridge->pending_retrieve_cookies_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnCookiesRetrieved_003) {
  std::string cookies = "test";
  auto mock_resource_getter_ = new MockMediaResourceGetter();
  EXPECT_CALL(*mock_resource_getter_, GetAuthCredentials(_, _)).Times(1);
  EXPECT_CALL(*mock_client_, GetMediaResourceGetter())
      .WillRepeatedly(Return(mock_resource_getter_));
  bridge->OnCookiesRetrieved(cookies);
  delete mock_resource_getter_;
  mock_resource_getter_ = nullptr;
}

TEST_F(OHOSMediaPlayerBridgeTests, OnCookiesRetrieved_004) {
  std::string cookies = "test";
  auto mock_resource_getter_ = new MockMediaResourceGetter();
  EXPECT_CALL(*mock_resource_getter_, GetAuthCredentials(_, _)).Times(1);
  EXPECT_CALL(*mock_client_, GetMediaResourceGetter())
      .WillRepeatedly(Return(mock_resource_getter_));
  bridge->should_prepare_on_retrieved_cookies_ = true;
  bridge->OnCookiesRetrieved(cookies);
  EXPECT_FALSE(bridge->should_prepare_on_retrieved_cookies_);
  delete mock_resource_getter_;
  mock_resource_getter_ = nullptr;
}

TEST_F(OHOSMediaPlayerBridgeTests, OnCookiesRetrieved_005) {
  std::string cookies = "test";
  auto mock_resource_getter_ = new MockMediaResourceGetter();
  EXPECT_CALL(*mock_resource_getter_, GetAuthCredentials(_, _)).Times(1);
  EXPECT_CALL(*mock_client_, GetMediaResourceGetter())
      .WillRepeatedly(Return(mock_resource_getter_));
  bridge->should_prepare_on_retrieved_cookies_ = true;
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, SetMediaSourceHeader(_, _))
      .WillOnce(Return(1));
  EXPECT_CALL(*mock_player_adapter, SetSource(_)).WillOnce(Return(1));
  bridge->player_ = std::move(mock_player_adapter);
  testing::internal::CaptureStderr();
  bridge->OnCookiesRetrieved(cookies);
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find("SetPlayerSourceHeader error:ret="),
            std::string::npos);
  delete mock_resource_getter_;
  mock_resource_getter_ = nullptr;
}

TEST_F(OHOSMediaPlayerBridgeTests, OnCookiesRetrieved_006) {
  std::string cookies = "test";
  auto mock_resource_getter_ = new MockMediaResourceGetter();
  EXPECT_CALL(*mock_resource_getter_, GetAuthCredentials(_, _)).Times(1);
  EXPECT_CALL(*mock_client_, GetMediaResourceGetter())
      .WillRepeatedly(Return(mock_resource_getter_));
  bridge->should_prepare_on_retrieved_cookies_ = true;
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, SetMediaSourceHeader(_, _))
      .WillOnce(Return(0));
  EXPECT_CALL(*mock_player_adapter, SetSource(_)).Times(0);
  bridge->player_ = std::move(mock_player_adapter);
  bridge->OnCookiesRetrieved(cookies);
  delete mock_resource_getter_;
  mock_resource_getter_ = nullptr;
}

TEST_F(OHOSMediaPlayerBridgeTests, OnAuthCredentialsRetrieved_001) {
  std::u16string username = u"test";
  std::u16string password = u"test";
  bridge->OnAuthCredentialsRetrieved(username, password);
  EXPECT_NE(bridge->url_, *gurl_.get());
}

TEST_F(OHOSMediaPlayerBridgeTests, OnAuthCredentialsRetrieved_002) {
  std::u16string username = u"test";
  std::u16string password;
  bridge->OnAuthCredentialsRetrieved(username, password);
  EXPECT_NE(bridge->url_, *gurl_.get());
}

TEST_F(OHOSMediaPlayerBridgeTests, OnAuthCredentialsRetrieved_003) {
  std::u16string username;
  std::u16string password;
  bridge->OnAuthCredentialsRetrieved(username, password);
  EXPECT_EQ(bridge->url_, *gurl_.get());
}

TEST_F(OHOSMediaPlayerBridgeTests, GetPlayerHeadersInternal_001) {
  std::string cookies = "test";
  std::string user_agent_;
  auto bridge_ = new OHOSMediaPlayerBridge(
      *gurl_.get(), site_for_cookies, top_frame_origin, user_agent_,
      storage_access_api_status_, hide_url_log, mock_client_.get(),
      allow_credentials, is_hls, headers, grantMediaFileAccessDirs);
  bridge_->cookies_ = cookies;
  bridge_->headers_.emplace("test", "test");
  bridge_->GetPlayerHeadersInternal();
  delete bridge_;
  bridge_ = nullptr;
}

TEST_F(OHOSMediaPlayerBridgeTests, Start_001) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->prepared_ = false;
  bridge->pending_play_ = false;
  bridge->Start();
  EXPECT_TRUE(bridge->pending_play_);
}

TEST_F(OHOSMediaPlayerBridgeTests, Start_002) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, Play()).Times(1);
  bridge->player_ = std::move(mock_player_adapter);
  bridge->prepared_ = true;
  bridge->Start();
  EXPECT_TRUE(bridge->prepared_);
  EXPECT_NE(bridge->player_, nullptr);
}

TEST_F(OHOSMediaPlayerBridgeTests, Start_003) {
  bridge->player_ = nullptr;
  bridge->pending_play_ = false;
  bridge->Start();
  EXPECT_TRUE(bridge->pending_play_);
}

TEST_F(OHOSMediaPlayerBridgeTests, Prepare_001) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->Prepare();
  EXPECT_NE(bridge->player_, nullptr);
}

TEST_F(OHOSMediaPlayerBridgeTests, Prepare_002) {
  bridge->player_ = nullptr;
  MockGURL url;
  bridge->url_ = url;
  EXPECT_CALL(url, SchemeIsBlob()).WillRepeatedly(Return(false));
  bridge->Prepare();
  EXPECT_TRUE(bridge->player_);
}

TEST_F(OHOSMediaPlayerBridgeTests, Prepare_003) {
  bridge->player_ = nullptr;
  MockGURL url;
  bridge->url_ = url;
  EXPECT_CALL(url, SchemeIsBlob()).WillRepeatedly(Return(true));
  bridge->Prepare();
}

TEST_F(OHOSMediaPlayerBridgeTests, SetPlayerSurface_001) {
  bridge->player_ = nullptr;
  testing::internal::CaptureStderr();
  bridge->SetPlayerSurface();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(
      log_output.find("OHOSMediaPlayerBridge SetPlayerSurface player is null"),
      std::string::npos);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetPlayerSurface_002) {
  bridge->native_window_origin_ = reinterpret_cast<void*>(0x1234);
  testing::internal::CaptureStderr();
  bridge->SetPlayerSurface();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_EQ(log_output.find("OHOSMediaPlayerBridge GetNativeWindow is null"),
            std::string::npos);
}

// SetPlayerSurface became async (surface-id fetch via GpuProcessHost). With
// the default invalid native_window_id_ (-1) it fails fast with the
// "native_window id is invalid" log; SetVideoSurfaceNew/PrepareAsync in
// OnSurfaceIdForSurface are never reached.
TEST_F(OHOSMediaPlayerBridgeTests, SetPlayerSurface_003) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, PrepareAsync()).Times(0);
  EXPECT_CALL(*mock_player_adapter, SetVideoSurfaceNew(_)).Times(0);
  bridge->player_ = std::move(mock_player_adapter);
  testing::internal::CaptureStderr();
  bridge->SetPlayerSurface();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find("native_window id is invalid"), std::string::npos);
}

// SetPlayerSurface: player_ null -> early return before the async
// surface-id fetch (the GpuProcessHost::Get() branch cannot be reached
// safely in the UT process, it hard-crashes without browser scaffolding).
TEST_F(OHOSMediaPlayerBridgeTests, SetPlayerSurface_004) {
  bridge->player_ = nullptr;
  bridge->SetNativeWindowSurface(5);
  testing::internal::CaptureStderr();
  bridge->SetPlayerSurface();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find("SetPlayerSurface player is null"),
            std::string::npos);
}

TEST_F(OHOSMediaPlayerBridgeTests, StartInternal_001) {
  bridge->prepared_ = true;
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, Play()).Times(1);
  bridge->player_ = std::move(mock_player_adapter);
  bridge->StartInternal();
  EXPECT_NE(bridge->player_, nullptr);
  EXPECT_TRUE(bridge->player_);
}

TEST_F(OHOSMediaPlayerBridgeTests, StartInternal_002) {
  bridge->prepared_ = false;
  bridge->player_ = nullptr;
  bridge->StartInternal();
  EXPECT_FALSE(bridge->player_);
}

TEST_F(OHOSMediaPlayerBridgeTests, StartInternal_003) {
  bridge->prepared_ = false;
  bridge->player_ = std::make_unique<MockPlayerAdapter>();
  bridge->StartInternal();
  EXPECT_FALSE(bridge->prepared_);
}

TEST_F(OHOSMediaPlayerBridgeTests, StartInternal_004) {
  bridge->prepared_ = true;
  bridge->player_ = std::make_unique<MockPlayerAdapter>();
  bridge->pause_when_prepared_ = true;
  bridge->StartInternal();
  EXPECT_FALSE(bridge->pause_when_prepared_);
}

TEST_F(OHOSMediaPlayerBridgeTests, Pause_001) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PLAYER_IDLE;
  bridge->Pause();
  EXPECT_TRUE(bridge->player_);
}

TEST_F(OHOSMediaPlayerBridgeTests, Pause_002) {
  bridge->player_ = nullptr;
  bridge->Pause();
  EXPECT_FALSE(bridge->player_);
}

TEST_F(OHOSMediaPlayerBridgeTests, Pause__003) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, Pause()).WillRepeatedly(Return(1));
  bridge->player_ = std::move(mock_player_adapter);
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PLAYER_STARTED;
  bridge->Pause();
  EXPECT_EQ(bridge->player_state_, OHOS::NWeb::PlayerAdapter::PLAYER_STARTED);
}

TEST_F(OHOSMediaPlayerBridgeTests, Pause__004) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, Pause()).WillRepeatedly(Return(0));
  bridge->current_volume_ = 0;
  bridge->player_ = std::move(mock_player_adapter);
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PLAYER_STARTED;
  bridge->Pause();
  auto ret = bridge->IsAudible(bridge->current_volume_);
  EXPECT_FALSE(ret);
}

TEST_F(OHOSMediaPlayerBridgeTests, Pause__005) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, Pause()).WillRepeatedly(Return(0));
  bridge->current_volume_ = 1;
  bridge->player_ = std::move(mock_player_adapter);
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PLAYER_STARTED;
  auto mock_client = std::make_unique<MockClient>();
  EXPECT_CALL(*mock_client, OnAudioStateChanged(false)).Times(1);
  bridge->client_ = mock_client.get();
  bridge->Pause();
  auto ret = bridge->IsAudible(bridge->current_volume_);
  EXPECT_TRUE(ret);
}

TEST_F(OHOSMediaPlayerBridgeTests, Pause_006) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PLAYER_PAUSED;
  testing::internal::CaptureStderr();
  bridge->Pause();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_EQ(log_output.find(
                "OHOSMediaPlayerBridge Pause when perpared, player_state_ is:"),
            std::string::npos);
}

TEST_F(OHOSMediaPlayerBridgeTests, Pause_007) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PLAYER_STOPPED;
  testing::internal::CaptureStderr();
  bridge->Pause();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_EQ(log_output.find(
                "OHOSMediaPlayerBridge Pause when perpared, player_state_ is:"),
            std::string::npos);
}

TEST_F(OHOSMediaPlayerBridgeTests, Pause_008) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PLAYER_PREPARED;
  testing::internal::CaptureStderr();
  bridge->Pause();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_EQ(log_output.find(
                "OHOSMediaPlayerBridge Pause when perpared, player_state_ is:"),
            std::string::npos);
}

TEST_F(OHOSMediaPlayerBridgeTests, Pause_009) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PLAYER_PLAYBACK_COMPLETE;
  testing::internal::CaptureStderr();
  bridge->Pause();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_EQ(log_output.find(
                "OHOSMediaPlayerBridge Pause when perpared, player_state_ is:"),
            std::string::npos);
}

TEST_F(OHOSMediaPlayerBridgeTests, Pause_010) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PLAYER_PLAYBACK_COMPLETE;
  bridge->pending_play_ = true;
  testing::internal::CaptureStderr();
  bridge->Pause();
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find(
                "OHOSMediaPlayerBridge Pause when perpared, player_state_ is:"),
            std::string::npos);
}

TEST_F(OHOSMediaPlayerBridgeTests, SeekTo_002) {
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PLAYER_STOPPED;
  bridge->prepared_ = true;
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter_,
              Seek(time_delta.InMilliseconds(),
                   OHOS::NWeb::PlayerSeekMode::SEEK_CLOSEST))
      .Times(1);
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->SeekTo(time_delta);
  EXPECT_FALSE(bridge->should_seek_on_prepare_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SeekTo_003) {
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PLAYER_STOPPED;
  bridge->prepared_ = false;
  bridge->should_seek_on_prepare_ = false;
  bridge->SeekTo(time_delta);
  EXPECT_TRUE(bridge->should_seek_on_prepare_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SeekInternal_001) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter_,
              Seek(time_delta.InMilliseconds(),
                   OHOS::NWeb::PlayerSeekMode::SEEK_CLOSEST))
      .WillRepeatedly(Return(1));
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->seek_complete_ = true;
  bridge->SeekInternal(time_delta);
  EXPECT_TRUE(bridge->seek_complete_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SeekInternal_002) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter_,
              Seek(time_delta.InMilliseconds(),
                   OHOS::NWeb::PlayerSeekMode::SEEK_CLOSEST))
      .WillRepeatedly(Return(0));
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->seek_complete_ = true;
  bridge->SeekInternal(time_delta);
  EXPECT_FALSE(bridge->seek_complete_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SeekInternal_003) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter_,
              Seek(time_delta.InMilliseconds(),
                   OHOS::NWeb::PlayerSeekMode::SEEK_PREVIOUS_SYNC))
      .WillRepeatedly(Return(0));
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->seeking_back_complete_ = true;
  testing::internal::CaptureStderr();
  bridge->SeekInternal(time_delta);
  EXPECT_FALSE(bridge->seek_complete_);
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find("OHOSMediaPlayerBridge::SeekTo mode=FAKE_SEEK"),
            std::string::npos);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVolume_001) {
  float volume_ = 0;
  bool is_muted = false;
  bridge->prepared_ = false;
  bridge->should_set_volume_on_prepare_ = false;
  bridge->SetVolume(volume_, is_muted);
  EXPECT_TRUE(bridge->should_set_volume_on_prepare_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVolume_002) {
  float volume_ = 0;
  bool is_muted = false;
  bridge->prepared_ = true;
  bridge->player_ = nullptr;
  bridge->SetVolume(volume_, is_muted);
  EXPECT_FALSE(bridge->player_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVolume_003) {
  float volume_ = 0;
  bridge->current_volume_ = 1;
  bool is_muted = false;
  bridge->prepared_ = true;
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, SetVolume(volume_, volume_))
      .WillRepeatedly(Return(1));
  bridge->player_ = std::move(mock_player_adapter);
  bridge->SetVolume(volume_, is_muted);
  EXPECT_NE(bridge->current_volume_, volume_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVolume_004) {
  float volume_ = 0;
  bool is_muted = false;
  bridge->prepared_ = true;
  bridge->current_volume_ = 0;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED;
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, SetVolume(volume_, volume_))
      .WillRepeatedly(Return(0));
  bridge->player_ = std::move(mock_player_adapter);
  bridge->SetVolume(volume_, is_muted);
  EXPECT_EQ(bridge->player_state_,
            OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVolume_005) {
  float volume_ = 0;
  bool is_muted = false;
  bridge->prepared_ = true;
  bridge->current_volume_ = 1;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED;
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, SetVolume(volume_, volume_))
      .WillRepeatedly(Return(0));
  auto mock_client = std::make_unique<MockClient>();
  EXPECT_CALL(*mock_client, OnAudioStateChanged(false)).Times(1);
  bridge->client_ = mock_client.get();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->SetVolume(volume_, is_muted);
  EXPECT_EQ(bridge->player_state_,
            OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED);
  auto ret = bridge->IsAudible(bridge->current_volume_);
  EXPECT_FALSE(ret);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVolume_006) {
  float volume_ = 1;
  bool is_muted = true;
  bridge->prepared_ = true;
  bridge->current_volume_ = -1;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED;
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, SetVolume(0, 0)).WillRepeatedly(Return(0));
  auto mock_client = std::make_unique<MockClient>();
  EXPECT_CALL(*mock_client, OnAudioStateChanged(true)).Times(1);
  bridge->client_ = mock_client.get();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->SetVolume(volume_, is_muted);
  EXPECT_EQ(bridge->current_volume_, volume_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVolume_007) {
  float volume_ = 1;
  bool is_muted = true;
  bridge->prepared_ = true;
  bridge->current_volume_ = -1;
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_IDLE;
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, SetVolume(0, 0)).WillRepeatedly(Return(0));
  auto mock_client = std::make_unique<MockClient>();
  EXPECT_CALL(*mock_client, OnAudioStateChanged(true)).Times(0);
  EXPECT_CALL(*mock_client, OnAudioStateChanged(false)).Times(0);
  bridge->client_ = mock_client.get();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->SetVolume(volume_, is_muted);
  EXPECT_EQ(bridge->current_volume_, volume_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVolume_008) {
  float volume_ = 1;
  bool is_muted = true;
  bridge->prepared_ = true;
  bridge->current_volume_ = 1;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED;
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, SetVolume(0, 0)).WillRepeatedly(Return(0));
  auto mock_client = std::make_unique<MockClient>();
  EXPECT_CALL(*mock_client, OnAudioStateChanged(false)).Times(0);
  bridge->client_ = mock_client.get();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->SetVolume(volume_, is_muted);
  EXPECT_EQ(bridge->current_volume_, volume_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVolume_009) {
  float volume_ = -1;
  bool is_muted = true;
  bridge->prepared_ = true;
  bridge->current_volume_ = 1;
  bridge->player_state_ = OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_IDLE;
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, SetVolume(0, 0)).WillRepeatedly(Return(0));
  auto mock_client = std::make_unique<MockClient>();
  EXPECT_CALL(*mock_client, OnAudioStateChanged(false)).Times(0);
  bridge->client_ = mock_client.get();
  bridge->player_ = std::move(mock_player_adapter);
  bridge->SetVolume(volume_, is_muted);
  EXPECT_EQ(bridge->current_volume_, volume_);
}

TEST_F(OHOSMediaPlayerBridgeTests, PropagateDuration) {
  auto mock_client = std::make_shared<MockClient>();
  EXPECT_CALL(*mock_client, OnMediaDurationChanged(time_delta)).Times(1);
  bridge->client_ = mock_client.get();
  bridge->PropagateDuration(time_delta);
  EXPECT_EQ(bridge->duration_, time_delta);
}

TEST_F(OHOSMediaPlayerBridgeTests, GetDuration_001) {
  int32_t value = -1;
  std::unique_ptr<MockPlayerAdapter> mock_player_adapter_ =
      std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter_, GetDuration(value)).Times(1);
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->prepared_ = true;
  bridge->GetDuration();
  EXPECT_NE(bridge->player_, nullptr);
  EXPECT_TRUE(bridge->prepared_);
}

TEST_F(OHOSMediaPlayerBridgeTests, GetDuration_002) {
  std::unique_ptr<MockPlayerAdapter> mock_player_adapter_ =
      std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->prepared_ = false;
  bridge->GetDuration();
  EXPECT_FALSE(bridge->prepared_);
}

TEST_F(OHOSMediaPlayerBridgeTests, GetDuration_003) {
  bridge->player_ = nullptr;
  bridge->GetDuration();
  EXPECT_FALSE(bridge->player_);
}

TEST_F(OHOSMediaPlayerBridgeTests, GetMediaTime_002) {
  bridge->pending_seek_ = time_delta;
  bridge->prepared_ = true;
  bridge->player_ = std::make_unique<MockPlayerAdapter>();
  bridge->seek_complete_ = false;
  bridge->fake_seek_complete_ = false;
  base::TimeDelta time = bridge->GetMediaTime();
  EXPECT_EQ(time, time_delta);
}

TEST_F(OHOSMediaPlayerBridgeTests, GetMediaTime_003) {
  bridge->pending_seek_ = time_delta;
  bridge->prepared_ = false;
  bridge->player_ = std::make_unique<MockPlayerAdapter>();
  base::TimeDelta time = bridge->GetMediaTime();
  EXPECT_EQ(time, time_delta);
}

TEST_F(OHOSMediaPlayerBridgeTests, GetMediaTime_004) {
  bridge->pending_seek_ = time_delta;
  bridge->player_ = nullptr;
  base::TimeDelta time = bridge->GetMediaTime();
  EXPECT_EQ(time, time_delta);
}

TEST_F(OHOSMediaPlayerBridgeTests, GetMediaTime_005) {
  int32_t value = -1;
  std::unique_ptr<MockPlayerAdapter> mock_player_adapter_ =
      std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter_, GetCurrentTime(value)).Times(1);
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->prepared_ = true;
  bridge->seek_complete_ = true;
  bridge->GetMediaTime();
  EXPECT_TRUE(bridge->prepared_);
  EXPECT_TRUE(bridge->seek_complete_);
}

TEST_F(OHOSMediaPlayerBridgeTests, GetMediaTime_006) {
  int32_t value = -1;
  std::unique_ptr<MockPlayerAdapter> mock_player_adapter_ =
      std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter_, GetCurrentTime(value)).WillOnce(Return(1));
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->prepared_ = true;
  bridge->fake_seek_complete_ = false;
  bridge->seek_complete_ = true;
  base::TimeDelta time = bridge->GetMediaTime();
  EXPECT_EQ(time, base::Milliseconds(value));
}

TEST_F(OHOSMediaPlayerBridgeTests, SeekDone) {
  bridge->seek_complete_ = false;
  bridge->SeekDone();
  EXPECT_TRUE(bridge->seek_complete_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetPlaybackSpeed_001) {
  PlaybackRateMode mode = OHOS::NWeb::PlaybackRateMode::SPEED_FORWARD_1_00_X;
  std::unique_ptr<MockPlayerAdapter> mock_player_adapter_ =
      std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter_, SetPlaybackSpeed(mode))
      .WillOnce(Return(0));
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->SetPlaybackSpeed(mode);
  EXPECT_NE(bridge->player_, nullptr);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetPlaybackSpeed_002) {
  PlaybackRateMode mode = OHOS::NWeb::PlaybackRateMode::SPEED_FORWARD_1_00_X;
  std::unique_ptr<MockPlayerAdapter> mock_player_adapter_ =
      std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter_, SetPlaybackSpeed(mode))
      .WillOnce(Return(1));
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->SetPlaybackSpeed(mode);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetPlaybackSpeed_003) {
  PlaybackRateMode mode = OHOS::NWeb::PlaybackRateMode::SPEED_FORWARD_1_00_X;
  bridge->player_ = nullptr;
  bridge->SetPlaybackSpeed(mode);
  EXPECT_FALSE(bridge->player_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnEnd) {
  auto mock_client = std::make_unique<MockClient>();
  EXPECT_CALL(*mock_client, OnPlaybackComplete()).Times(1);
  bridge->client_ = mock_client.get();
  bridge->OnEnd();
  EXPECT_NE(bridge->client_, nullptr);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnError) {
  int32_t error_code = 0;
  auto mock_client = std::make_unique<MockClient>();
  EXPECT_CALL(*mock_client, OnError(error_code)).Times(1);
  bridge->client_ = mock_client.get();
  bridge->OnError(error_code);
  EXPECT_NE(bridge->client_, nullptr);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_001) {
  bridge->player_ = nullptr;
  MockPlayerAdapter::PlayerStates PlayerStates = PlayerAdapter::PLAYER_PREPARED;
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_FALSE(bridge->player_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_002) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates =
      PlayerAdapter::PLAYER_PLAYBACK_COMPLETE;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PLAYBACK_COMPLETE;
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_EQ(bridge->player_state_,
            OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PLAYBACK_COMPLETE);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_003) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates =
      PlayerAdapter::PLAYER_PLAYBACK_COMPLETE;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED;
  bridge->current_volume_ = 1;
  auto mock_client = std::make_unique<MockClient>();
  EXPECT_CALL(*mock_client, OnAudioStateChanged(false)).Times(1);
  bridge->client_ = mock_client.get();
  bridge->OnPlayerStateUpdate(PlayerStates);
  auto ret = bridge->IsAudible(bridge->current_volume_);
  EXPECT_TRUE(ret);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_004) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates =
      PlayerAdapter::PLAYER_PLAYBACK_COMPLETE;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED;
  bridge->current_volume_ = 0;
  bridge->OnPlayerStateUpdate(PlayerStates);
  auto ret = bridge->IsAudible(bridge->current_volume_);
  EXPECT_FALSE(ret);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_005) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates = PlayerAdapter::PLAYER_STARTED;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_RELEASED;
  bridge->current_volume_ = 1;
  auto mock_client = std::make_unique<MockClient>();
  EXPECT_CALL(*mock_client, OnAudioStateChanged(true)).Times(1);
  bridge->client_ = mock_client.get();
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_EQ(bridge->player_state_,
            OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_006) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates = PlayerAdapter::PLAYER_STARTED;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_RELEASED;
  bridge->current_volume_ = 0;
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_EQ(bridge->current_volume_, 0);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_07) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates =
      PlayerAdapter::PLAYER_STATE_ERROR;
  bridge->prepared_ = true;
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_FALSE(bridge->prepared_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_08) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates = PlayerAdapter::PLAYER_IDLE;
  bridge->prepared_ = true;
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_FALSE(bridge->prepared_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_09) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates =
      PlayerAdapter::PLAYER_INITIALIZED;
  bridge->prepared_ = true;
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_FALSE(bridge->prepared_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_010) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates =
      PlayerAdapter::PLAYER_PREPARING;
  bridge->prepared_ = true;
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_FALSE(bridge->prepared_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_011) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates =
      PlayerAdapter::PLAYER_PREPARING;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PLAYBACK_COMPLETE;
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_EQ(bridge->player_state_,
            OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PREPARING);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_012) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates = PlayerAdapter::PLAYER_PREPARED;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PREPARED;
  bridge->should_seek_on_prepare_ = true;
  EXPECT_EQ(bridge->player_state_,
            OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PREPARED);
  EXPECT_CALL(*static_cast<MockPlayerAdapter*>(bridge->player_.get()),
              GetDuration(testing::_))
      .Times(1)
      .WillOnce(Return(5));
  EXPECT_CALL(*mock_client_, OnMediaDurationChanged(testing::_)).Times(1);
  EXPECT_CALL(*static_cast<MockPlayerAdapter*>(bridge->player_.get()),
              Seek(testing::_, testing::_));
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_EQ(PlayerStates, bridge->player_state_);
  ASSERT_TRUE(bridge->prepared_);
  ASSERT_FALSE(bridge->should_seek_on_prepare_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_013) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates = PlayerAdapter::PLAYER_PREPARED;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PREPARED;
  EXPECT_CALL(*static_cast<MockPlayerAdapter*>(bridge->player_.get()),
              GetDuration(testing::_))
      .Times(1)
      .WillOnce(Return(5));
  EXPECT_CALL(*mock_client_, OnMediaDurationChanged(testing::_)).Times(1);
  EXPECT_CALL(*static_cast<MockPlayerAdapter*>(bridge->player_.get()),
              SetVolume(testing::_, testing::_));
  bridge->should_seek_on_prepare_ = false;
  bridge->should_set_volume_on_prepare_ = true;
  ASSERT_TRUE(bridge->player_);
  EXPECT_EQ(bridge->player_state_,
            OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PREPARED);
  ASSERT_FALSE(bridge->should_seek_on_prepare_);
  ASSERT_TRUE(bridge->should_set_volume_on_prepare_);
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_EQ(PlayerStates, bridge->player_state_);
  ASSERT_TRUE(bridge->prepared_);
  ASSERT_FALSE(bridge->should_set_volume_on_prepare_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_014) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates = PlayerAdapter::PLAYER_PREPARED;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PREPARED;
  EXPECT_CALL(*static_cast<MockPlayerAdapter*>(bridge->player_.get()),
              GetDuration(testing::_))
      .Times(1)
      .WillOnce(Return(5));
  EXPECT_CALL(*mock_client_, OnMediaDurationChanged(testing::_)).Times(1);
  EXPECT_CALL(*static_cast<MockPlayerAdapter*>(bridge->player_.get()), Play());
  bridge->should_seek_on_prepare_ = false;
  bridge->should_set_volume_on_prepare_ = false;
  bridge->pending_play_ = true;
  ASSERT_TRUE(bridge->player_);
  EXPECT_EQ(bridge->player_state_,
            OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PREPARED);
  ASSERT_FALSE(bridge->should_seek_on_prepare_);
  ASSERT_FALSE(bridge->should_set_volume_on_prepare_);
  ASSERT_TRUE(bridge->pending_play_);
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_EQ(PlayerStates, bridge->player_state_);
  ASSERT_FALSE(bridge->pending_play_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_015) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates =
      PlayerAdapter::PLAYER_PREPARING;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED;
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_EQ(bridge->player_state_,
            OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PREPARING);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_016) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates = PlayerAdapter::PLAYER_PREPARED;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PREPARED;
  EXPECT_CALL(*static_cast<MockPlayerAdapter*>(bridge->player_.get()),
              GetDuration(testing::_))
      .Times(1)
      .WillOnce(Return(5));
  EXPECT_CALL(*mock_client_, OnMediaDurationChanged(testing::_)).Times(1);
  bridge->should_seek_on_prepare_ = false;
  bridge->should_set_volume_on_prepare_ = false;
  bridge->pending_play_ = false;
  bridge->pause_when_prepared_ = true;
  ASSERT_TRUE(bridge->player_);
  EXPECT_EQ(bridge->player_state_,
            OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_PREPARED);
  ASSERT_FALSE(bridge->should_seek_on_prepare_);
  ASSERT_FALSE(bridge->should_set_volume_on_prepare_);
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_EQ(PlayerStates, bridge->player_state_);
  ASSERT_FALSE(bridge->pause_when_prepared_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_017) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  MockPlayerAdapter::PlayerStates PlayerStates = PlayerAdapter::PLAYER_STARTED;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_RELEASED;
  bridge->current_volume_ = 0;
  bridge->OnPlayerStateUpdate(PlayerStates);
  EXPECT_EQ(bridge->current_volume_, 0);
}

TEST_F(OHOSMediaPlayerBridgeTests, CheckIsPathValid_001) {
  std::vector<std::string> newDirs = {"test"};
  auto bridge_ = new OHOSMediaPlayerBridge(
      *gurl_.get(), site_for_cookies, top_frame_origin, user_agent,
      storage_access_api_status_, hide_url_log, mock_client_.get(),
      allow_credentials, is_hls, headers, newDirs);
  EXPECT_NE(bridge_, nullptr);
  EXPECT_FALSE(bridge_->CheckIsPathValid("test"));
  delete bridge_;
  bridge_ = nullptr;
}

TEST_F(OHOSMediaPlayerBridgeTests, SetFdSource_001) {
  std::vector<std::string> newDirs = {"test"};
  auto bridge_ = new OHOSMediaPlayerBridge(
      *gurl_.get(), site_for_cookies, top_frame_origin, user_agent,
      storage_access_api_status_, hide_url_log, mock_client_.get(),
      allow_credentials, is_hls, headers, newDirs);
  EXPECT_NE(bridge_, nullptr);
  EXPECT_EQ(bridge_->SetFdSource("test"), -1);
  delete bridge_;
  bridge_ = nullptr;
}

TEST_F(OHOSMediaPlayerBridgeTests, OnVideoSizeChanged_001) {
  int32_t width = 1;
  int32_t height = 1;
  auto mock_client = std::make_unique<MockClient>();
  EXPECT_CALL(*mock_client, OnVideoSizeChanged(width, height)).Times(1);
  bridge->client_ = mock_client.get();
  bridge->OnVideoSizeChanged(width, height);
  EXPECT_NE(bridge->client_, nullptr);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnVideoSizeChanged_002) {
  int32_t width = 1;
  int32_t height = 1;
  bridge->client_ = nullptr;
  bridge->OnVideoSizeChanged(width, height);
  EXPECT_FALSE(bridge->client_);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerInterruptEvent_001) {
  int32_t value = 1;
  auto mock_client = std::make_unique<MockClient>();
  EXPECT_CALL(*mock_client, OnPlayerInterruptEvent(value)).Times(1);
  bridge->client_ = mock_client.get();
  bridge->OnPlayerInterruptEvent(value);
  EXPECT_NE(bridge->client_, nullptr);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerInterruptEvent_002) {
  int32_t value = 1;
  bridge->client_ = nullptr;
  bridge->OnPlayerInterruptEvent(value);
  EXPECT_FALSE(bridge->client_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetFdSource) {
  std::string path = "ISONT";
  int32_t ret = bridge->SetFdSource(path);
  EXPECT_EQ(ret, -1);
}

TEST_F(OHOSMediaPlayerBridgeTests, IsAudible) {
  float volume_f = 1;
  bool ret = bridge->IsAudible(volume_f);
  EXPECT_TRUE(ret);
}

#if BUILDFLAG(ARKWEB_MEDIA)
TEST_F(OHOSMediaPlayerBridgeTests, uv__get_addr_tag01) {
  void* test_addr = reinterpret_cast<void*>(0x12345678);
  uint64_t ret = bridge->uv__get_addr_tag(test_addr);
  EXPECT_NE(ret, 0);
}

TEST_F(OHOSMediaPlayerBridgeTests, uv__get_addr_tag02) {
  uint64_t ret = bridge->uv__get_addr_tag(nullptr);
  EXPECT_EQ(ret, 0);
}
#endif

#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
TEST_F(OHOSMediaPlayerBridgeTests, SetVideoSurfaceNew01) {
  int32_t surface_id = DEFAULT_VALUE;
  bridge->SetVideoSurfaceNew(surface_id);

  EXPECT_EQ(bridge->new_surface_id_, surface_id);
  EXPECT_EQ(bridge->pending_new_surface_id_, DEFAULT_VALUE);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVideoSurfaceNew02) {
  int32_t surface_id = DEFAULT_VALUE_ONE;
  bridge->new_surface_id_ = DEFAULT_VALUE_TWO;
  bridge->SetVideoSurfaceNew(surface_id);

  EXPECT_EQ(bridge->new_surface_id_, surface_id);
  EXPECT_EQ(bridge->pending_new_surface_id_, surface_id);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVideoSurfaceNew03) {
  int32_t surface_id = DEFAULT_VALUE_ONE;
  bridge->SetVideoSurfaceNew(surface_id);

  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter);

  EXPECT_EQ(bridge->new_surface_id_, surface_id);
  EXPECT_EQ(bridge->pending_new_surface_id_, surface_id);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVideoSurfaceNew04) {
  int32_t surface_id = DEFAULT_VALUE_ONE;
  bridge->SetVideoSurfaceNew(surface_id);
  bridge->player_ = nullptr;

  EXPECT_EQ(bridge->new_surface_id_, surface_id);
  EXPECT_EQ(bridge->pending_new_surface_id_, surface_id);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVideoSurfaceOld01) {
  bridge->new_surface_id_ = DEFAULT_VALUE_TWO;
  bridge->player_ = nullptr;
  bridge->SetVideoSurfaceOld();

  EXPECT_EQ(bridge->new_surface_id_, DEFAULT_VALUE);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVideoSurfaceOld02) {
  bridge->player_ = nullptr;
  bridge->SetVideoSurfaceOld();

  EXPECT_EQ(bridge->new_surface_id_, DEFAULT_VALUE);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVideoSurfaceOld03) {
  bridge->new_surface_id_ = DEFAULT_VALUE_TWO;
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter);

  bridge->SetVideoSurfaceOld();

  EXPECT_EQ(bridge->new_surface_id_, DEFAULT_VALUE);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVideoSurfaceOld04) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter);

  bridge->SetVideoSurfaceOld();

  EXPECT_EQ(bridge->new_surface_id_, DEFAULT_VALUE);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVideoSurfaceOld05) {
  auto mock_player_adapter = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock_player_adapter, SetVideoSurfaceNew(_))
      .WillRepeatedly(Return(-1));
  bridge->player_ = std::move(mock_player_adapter);
  bridge->SetVideoSurfaceOld();
  EXPECT_EQ(bridge->new_surface_id_, DEFAULT_VALUE);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVideoSurface01) {
  int32_t surface_id = DEFAULT_VALUE_ONE;
  bridge->SetVideoSurface(surface_id);

  EXPECT_EQ(bridge->new_surface_id_, surface_id);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetVideoSurface02) {
  int32_t surface_id = DEFAULT_VALUE;
  bridge->SetVideoSurface(surface_id);

  EXPECT_EQ(bridge->new_surface_id_, DEFAULT_VALUE);
}
#endif

#if BUILDFLAG(ARKWEB_PIP)
TEST_F(OHOSMediaPlayerBridgeTests, PipEnable01) {
  bridge->PipEnable(true);

  EXPECT_EQ(bridge->new_surface_id_, DEFAULT_VALUE);
}

TEST_F(OHOSMediaPlayerBridgeTests, PipEnable02) {
  bridge->PipEnable(false);

  EXPECT_EQ(bridge->new_surface_id_, DEFAULT_VALUE);
}
#endif

TEST_F(OHOSMediaPlayerBridgeTests, OnSeekBack01) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->pending_seek_ = base::Milliseconds(0);
  bridge->recording_seek_ = base::Milliseconds(0);

  bridge->OnSeekBack(base::Milliseconds(0));
  EXPECT_EQ(bridge->recording_seek_, base::Milliseconds(0));
}

TEST_F(OHOSMediaPlayerBridgeTests, OnSeekBack02) {
  bridge->player_ = nullptr;
  bridge->pending_seek_ = base::Milliseconds(1);
  bridge->recording_seek_ = base::Milliseconds(0);

  bridge->OnSeekBack(base::Milliseconds(0));
  EXPECT_EQ(bridge->recording_seek_, base::Milliseconds(0));
}

TEST_F(OHOSMediaPlayerBridgeTests, OnSeekBack03) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->pending_seek_ = base::Milliseconds(1);
  bridge->recording_seek_ = base::Milliseconds(0);

  bridge->OnSeekBack(base::Milliseconds(0));
  EXPECT_EQ(bridge->recording_seek_, base::Milliseconds(0));
}

TEST_F(OHOSMediaPlayerBridgeTests, OnSeekBack04) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->pending_seek_ = base::Milliseconds(1);
  bridge->recording_seek_ = base::Milliseconds(0);
  bridge->seek_complete_ = false;

  bridge->OnSeekBack(base::Milliseconds(0));
  EXPECT_EQ(bridge->recording_seek_, base::Milliseconds(-1));
}

TEST_F(OHOSMediaPlayerBridgeTests, OnSeekBack05) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->pending_seek_ = base::Milliseconds(1);
  bridge->recording_seek_ = base::Milliseconds(0);
  bridge->seek_complete_ = true;
  bridge->seeking_back_complete_ = true;

  bridge->OnSeekBack(base::Milliseconds(0));
  EXPECT_EQ(bridge->recording_seek_, base::Milliseconds(0));
}

TEST_F(OHOSMediaPlayerBridgeTests, OnSeekBack06) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->pending_seek_ = base::Milliseconds(1);
  bridge->recording_seek_ = base::Milliseconds(400);
  bridge->seek_complete_ = true;
  bridge->seeking_back_complete_ = false;

  bridge->OnSeekBack(base::Milliseconds(0));
  EXPECT_EQ(bridge->seeking_back_complete_, true);
}

TEST_F(OHOSMediaPlayerBridgeTests, OnSeekBack07) {
  auto mock_player_adapter_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock_player_adapter_);
  bridge->pending_seek_ = base::Milliseconds(1);
  bridge->recording_seek_ = base::Milliseconds(400);
  bridge->seek_complete_ = true;
  bridge->seeking_back_complete_ = false;
  bridge->client_ = nullptr;
  bridge->OnSeekBack(base::Milliseconds(0));
  EXPECT_FALSE(bridge->seeking_back_complete_);
}

TEST_F(OHOSMediaPlayerBridgeTests, CheckIsPathValid_002) {
  // Default fixture bridge has empty grantMediaFileAccessDirs_.
  // Real temp file -> non-empty real path -> empty-dirs early-return true.
  base::ScopedTempDir temp_dir;
  ASSERT_TRUE(temp_dir.CreateUniqueTempDir());
  base::FilePath file =
      temp_dir.GetPath().Append(FILE_PATH_LITERAL("valid.txt"));
  ASSERT_TRUE(base::WriteFile(file, "x"));
  EXPECT_TRUE(bridge->CheckIsPathValid(file.value()));
}

TEST_F(OHOSMediaPlayerBridgeTests, CheckIsPathValid_003) {
  // Allowed dir is the parent of the file -> IsParent() true inside the loop.
  base::ScopedTempDir dir;
  ASSERT_TRUE(dir.CreateUniqueTempDir());
  base::FilePath child = dir.GetPath().Append(FILE_PATH_LITERAL("child.txt"));
  ASSERT_TRUE(base::WriteFile(child, "x"));
  std::vector<std::string> dirs = {dir.GetPath().value()};
  auto bridge_ = new OHOSMediaPlayerBridge(
      *gurl_.get(), site_for_cookies, top_frame_origin, user_agent,
      storage_access_api_status_, hide_url_log, mock_client_.get(),
      allow_credentials, is_hls, headers, dirs);
  EXPECT_TRUE(bridge_->CheckIsPathValid(child.value()));
  delete bridge_;
  bridge_ = nullptr;
}

TEST_F(OHOSMediaPlayerBridgeTests, CheckIsPathValid_004) {
  // Allowed entry equals the file path itself -> `==` branch true.
  base::ScopedTempDir temp_dir;
  ASSERT_TRUE(temp_dir.CreateUniqueTempDir());
  base::FilePath file =
      temp_dir.GetPath().Append(FILE_PATH_LITERAL("valid.txt"));
  ASSERT_TRUE(base::WriteFile(file, "x"));
  std::vector<std::string> dirs = {file.value()};
  auto bridge_ = new OHOSMediaPlayerBridge(
      *gurl_.get(), site_for_cookies, top_frame_origin, user_agent,
      storage_access_api_status_, hide_url_log, mock_client_.get(),
      allow_credentials, is_hls, headers, dirs);
  EXPECT_TRUE(bridge_->CheckIsPathValid(file.value()));
  delete bridge_;
  bridge_ = nullptr;
}

TEST_F(OHOSMediaPlayerBridgeTests, CheckIsPathValid_005) {
  // File under a different temp dir than the single allowed entry.
  // Loop exhausts without a match -> return false.
  base::ScopedTempDir allowed;
  ASSERT_TRUE(allowed.CreateUniqueTempDir());
  base::ScopedTempDir other;
  ASSERT_TRUE(other.CreateUniqueTempDir());
  base::FilePath file = other.GetPath().Append(FILE_PATH_LITERAL("file.txt"));
  ASSERT_TRUE(base::WriteFile(file, "x"));
  std::vector<std::string> dirs = {allowed.GetPath().value()};
  auto bridge_ = new OHOSMediaPlayerBridge(
      *gurl_.get(), site_for_cookies, top_frame_origin, user_agent,
      storage_access_api_status_, hide_url_log, mock_client_.get(),
      allow_credentials, is_hls, headers, dirs);
  EXPECT_FALSE(bridge_->CheckIsPathValid(file.value()));
  delete bridge_;
  bridge_ = nullptr;
}

// --- Group B: SetFdSource (lines 593-624) ---

TEST_F(OHOSMediaPlayerBridgeTests, SetFdSource_002) {
  // Valid file  mock player; open() and fstat64() succeed -> success path.
  base::ScopedTempDir temp_dir;
  ASSERT_TRUE(temp_dir.CreateUniqueTempDir());
  base::FilePath file =
      temp_dir.GetPath().Append(FILE_PATH_LITERAL("media.bin"));
  ASSERT_TRUE(base::WriteFile(file, "hello"));
  auto mock = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock, SetSource(_, 0, 5)).WillOnce(Return(0));
  bridge->player_ = std::move(mock);
  EXPECT_EQ(bridge->SetFdSource(file.value()), 0);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetFdSource_003) {
  // Valid file, but PlayerAdapter::SetSource propagates an error code.
  base::ScopedTempDir temp_dir;
  ASSERT_TRUE(temp_dir.CreateUniqueTempDir());
  base::FilePath file =
      temp_dir.GetPath().Append(FILE_PATH_LITERAL("media.bin"));
  ASSERT_TRUE(base::WriteFile(file, "hello"));
  auto mock = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock, SetSource(_, _, _)).WillOnce(Return(-7));
  bridge->player_ = std::move(mock);
  EXPECT_EQ(bridge->SetFdSource(file.value()), -7);
}

// --- Group C: Prepare (real adapter via OhosAdapterHelper; lines 171-220) ---

TEST_F(OHOSMediaPlayerBridgeTests, Prepare_004) {
  // file:// scheme with a nonexistent path -> SetFdSource returns -1 ->
  // Prepare returns at lines 215-217 after the player is created.
  bridge->player_ = nullptr;
  MockGURL url;
  bridge->url_ = url;
  EXPECT_CALL(url, SchemeIsBlob()).WillRepeatedly(Return(false));
  EXPECT_CALL(url, SchemeIsFile()).WillRepeatedly(Return(true));
  EXPECT_CALL(url, GetContent()).WillRepeatedly(Return("/nonexistent"));
  bridge->Prepare();
  task_environment_.RunUntilIdle();
  EXPECT_TRUE(bridge->player_);
  EXPECT_FALSE(bridge->should_prepare_on_retrieved_cookies_);
}

TEST_F(OHOSMediaPlayerBridgeTests, Prepare_005) {
  // Non-file URL with pending_retrieve_cookies_ -> early return after setting
  // should_prepare_on_retrieved_cookies_ (lines 203-206).
  bridge->player_ = nullptr;
  MockGURL url;
  bridge->url_ = url;
  EXPECT_CALL(url, SchemeIsBlob()).WillRepeatedly(Return(false));
  EXPECT_CALL(url, SchemeIsFile()).WillRepeatedly(Return(false));
  bridge->pending_retrieve_cookies_ = true;
  bridge->Prepare();
  task_environment_.RunUntilIdle();
  EXPECT_TRUE(bridge->should_prepare_on_retrieved_cookies_);
}

TEST_F(OHOSMediaPlayerBridgeTests, SetPlayerSurface_005) {
  // Direct call to the async continuation (set up is not possible in UT
  // without a live GPU surface): a non-numeric surface id is rejected with
  // the "invalid surface_id_string" log before any native window work.
  auto mock = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock, SetVideoSurfaceNew(_)).Times(0);
  EXPECT_CALL(*mock, PrepareAsync()).Times(0);
  bridge->player_ = std::move(mock);
  testing::internal::CaptureStderr();
  bridge->OnSurfaceIdForSurface("not-a-number");
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find("invalid surface_id_string"), std::string::npos);
}

// --- Group F: OnSeekBack (lines 439-467) ---

TEST_F(OHOSMediaPlayerBridgeTests, OnSeekBack08) {
  // recording_seek_ (100ms) - extra_time_ (0) = 100ms, within the 300ms
  // tolerance -> line 456 condition false; no client callback, flag unchanged.
  auto mock = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(mock);
  bridge->pending_seek_ = base::Milliseconds(1);
  bridge->seek_complete_ = true;
  bridge->seeking_back_complete_ = false;
  bridge->recording_seek_ = base::Milliseconds(100);
  bridge->client_ = mock_client_.get();
  EXPECT_CALL(*mock_client_, OnPlayerSeekBack(_)).Times(0);
  bridge->OnSeekBack(base::Milliseconds(0));
  EXPECT_FALSE(bridge->seeking_back_complete_);
}

// --- Group G: GetMediaTime (lines 416-431). SetArgReferee drives the out-ref.
// ---

TEST_F(OHOSMediaPlayerBridgeTests, GetMediaTime_007) {
  // ret == 0 and time == 500 -> line 424 right operand (time == -1) false ->
  // returns Milliseconds(500).
  auto mock = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock, GetCurrentTime(_))
      .WillOnce(DoAll(SetArgReferee<0>(500), Return(0)));
  bridge->player_ = std::move(mock);
  bridge->prepared_ = true;
  bridge->seek_complete_ = true;
  bridge->fake_seek_complete_ = true;
  EXPECT_EQ(bridge->GetMediaTime(), base::Milliseconds(500));
}

TEST_F(OHOSMediaPlayerBridgeTests, GetMediaTime_008) {
  // seek_complete_ false but fake_seek_complete_ true -> inner && is false ->
  // the early-return guard is bypassed and GetCurrentTime drives the result.
  auto mock = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock, GetCurrentTime(_))
      .WillOnce(DoAll(SetArgReferee<0>(123), Return(0)));
  bridge->player_ = std::move(mock);
  bridge->prepared_ = true;
  bridge->seek_complete_ = false;
  bridge->fake_seek_complete_ = true;
  EXPECT_EQ(bridge->GetMediaTime(), base::Milliseconds(123));
}

TEST_F(OHOSMediaPlayerBridgeTests, GetMediaTime_009) {
  // ret == 0 and time == -1 -> livestream arc (line 424-428): the right
  // operand of the `&&` is true, so a system-time-derived value is returned.
  auto mock = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock, GetCurrentTime(_))
      .WillOnce(DoAll(SetArgReferee<0>(-1), Return(0)));
  bridge->player_ = std::move(mock);
  bridge->prepared_ = true;
  bridge->seek_complete_ = true;
  bridge->fake_seek_complete_ = true;
  // base::Time::Now() is always a large positive value, so the returned
  // delta (Milliseconds(system_time)) is strictly greater than zero.
  EXPECT_GT(bridge->GetMediaTime(), base::TimeDelta());
}

// --- Group H: OnCookiesRetrieved (lines 97-127) ---

TEST_F(OHOSMediaPlayerBridgeTests, OnCookiesRetrieved_007) {
  // should_prepare_on_retrieved_cookies_ true -> SetMediaSourceHeader fails
  // (ret=1) -> SetSource fallback succeeds (ret=0) -> SetPlayerSurface reached.
  // native_window_origin_ stays null so SetPlayerSurface returns safely.
  std::string cookies = "test";
  auto mock_resource_getter_ = new MockMediaResourceGetter();
  EXPECT_CALL(*mock_resource_getter_, GetAuthCredentials(_, _)).Times(1);
  EXPECT_CALL(*mock_client_, GetMediaResourceGetter())
      .WillRepeatedly(Return(mock_resource_getter_));
  bridge->should_prepare_on_retrieved_cookies_ = true;
  auto mock = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock, SetMediaSourceHeader(_, _)).WillOnce(Return(1));
  EXPECT_CALL(*mock, SetSource(_)).WillOnce(Return(0));
  bridge->player_ = std::move(mock);
  bridge->OnCookiesRetrieved(cookies);
  EXPECT_FALSE(bridge->should_prepare_on_retrieved_cookies_);
  delete mock_resource_getter_;
  mock_resource_getter_ = nullptr;
}

// --- Group I: Pause (lines 313-342) ---

TEST_F(OHOSMediaPlayerBridgeTests, Pause_011) {
  // player_ null short-circuits the left operand of the outer `||`;
  // pending_play_ true drives the right operand -> pause_when_prepared_ set.
  bridge->player_ = nullptr;
  bridge->pending_play_ = true;
  bridge->pause_when_prepared_ = false;
  bridge->Pause();
  EXPECT_TRUE(bridge->pause_when_prepared_);
}

// --- Group J: GetPlayerHeadersInternal (lines 142-155) ---

TEST_F(OHOSMediaPlayerBridgeTests, GetPlayerHeadersInternal_002) {
  // Default fixture: UA == "test", cookies empty, plus one extra header.
  bridge->cookies_.clear();
  bridge->headers_.emplace("X-Test", "v");
  auto h = bridge->GetPlayerHeadersInternal();
  EXPECT_EQ(h.size(), 2u);
  EXPECT_EQ(h["User-Agent"], "test");
  EXPECT_EQ(h["X-Test"], "v");
  EXPECT_EQ(h.count("Cookie"), 0u);
}

TEST_F(OHOSMediaPlayerBridgeTests, GetPlayerHeadersInternal_003) {
  // Empty UA, non-empty cookies -> only Cookie is inserted.
  std::string empty_ua;
  auto bridge_ = new OHOSMediaPlayerBridge(
      *gurl_.get(), site_for_cookies, top_frame_origin, empty_ua,
      storage_access_api_status_, hide_url_log, mock_client_.get(),
      allow_credentials, is_hls, headers, grantMediaFileAccessDirs);
  bridge_->cookies_ = "c=1";
  auto h = bridge_->GetPlayerHeadersInternal();
  EXPECT_EQ(h["Cookie"], "c=1");
  EXPECT_EQ(h.count("User-Agent"), 0u);
  delete bridge_;
  bridge_ = nullptr;
}

TEST_F(OHOSMediaPlayerBridgeTests, GetPlayerHeadersInternal_004) {
  // Both UA and cookies empty, no extra headers -> result map is empty.
  std::string empty_ua;
  auto bridge_ = new OHOSMediaPlayerBridge(
      *gurl_.get(), site_for_cookies, top_frame_origin, empty_ua,
      storage_access_api_status_, hide_url_log, mock_client_.get(),
      allow_credentials, is_hls, headers, grantMediaFileAccessDirs);
  auto h = bridge_->GetPlayerHeadersInternal();
  EXPECT_TRUE(h.empty());
  delete bridge_;
  bridge_ = nullptr;
}

// --- Group K: OnPlayerStateUpdate (lines 490-556) ---

TEST_F(OHOSMediaPlayerBridgeTests, OnPlayerStateUpdate_018) {
  // new state STARTED == old state STARTED -> right operand of line 513 `&&`
  // is false -> no audio notification is dispatched.
  bridge->player_ = std::make_unique<MockPlayerAdapter>();
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED;
  bridge->current_volume_ = 1;
  EXPECT_CALL(*mock_client_, OnAudioStateChanged(_)).Times(0);
  bridge->OnPlayerStateUpdate(
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED);
  EXPECT_EQ(bridge->player_state_,
            OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED);
}

// --- Group L: trivial entry coverage ---

TEST_F(OHOSMediaPlayerBridgeTests, SetNativeWindowSurface_001) {
  bridge->SetNativeWindowSurface(7);
  EXPECT_EQ(bridge->native_window_id_, 7);
}

TEST_F(OHOSMediaPlayerBridgeTests, FinishPaint_001) {
  bridge->FinishPaint(0);
  SUCCEED();
}

TEST_F(OHOSMediaPlayerBridgeTests, OnBufferAvailable_001) {
  bridge->OnBufferAvailable(nullptr);
  SUCCEED();
}
// ---- Phase 2 — Additional branch-coverage tests ----

// Pause with player_state_ in an unusual state (PLAYER_RELEASED) and
// pending_play_ = false: L314-329 left operand of || is true →
// pause_when_prepared_ = true.
TEST_F(OHOSMediaPlayerBridgeTests, Pause_unusual_state) {
  auto player = std::make_unique<MockPlayerAdapter>();
  MockPlayerAdapter* raw_player = player.get();
  bridge->player_ = std::move(player);
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_RELEASED;
  bridge->pending_play_ = false;
  EXPECT_CALL(*raw_player, Pause()).WillOnce(Return(0));
  bridge->Pause();
  EXPECT_TRUE(bridge->pause_when_prepared_);
}

// SeekInternal with seeking_back_complete_ = true: fake seek succeeds,
// fake_seek_complete_ should NOT be set to false (L365-366 FALSE).
TEST_F(OHOSMediaPlayerBridgeTests,
       SeekInternal_fake_seek_preserves_fake_seek_complete) {
  auto player = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(player);
  bridge->prepared_ = true;
  bridge->seeking_back_complete_ = true;
  bridge->fake_seek_complete_ = true;
  bridge->seek_complete_ = true;
  // When seeking_back_complete_ is true, player_->Seek is NOT called (ret=0
  // from fake seek)
  bridge->SeekInternal(base::Milliseconds(1000));
  EXPECT_TRUE(bridge->fake_seek_complete_);
  EXPECT_FALSE(bridge->seek_complete_);
  EXPECT_FALSE(bridge->seeking_back_complete_);
}

// SeekInternal with player_->Seek returning error (L362-363).
TEST_F(OHOSMediaPlayerBridgeTests, SeekInternal_seek_error) {
  auto player = std::make_unique<MockPlayerAdapter>();
  MockPlayerAdapter* raw_player = player.get();
  EXPECT_CALL(*raw_player, Seek(_, _)).WillOnce(Return(-1));
  bridge->player_ = std::move(player);
  bridge->prepared_ = true;
  bridge->seeking_back_complete_ = false;
  bridge->SeekInternal(base::Milliseconds(1000));
  // On error, seek_complete_ should NOT be changed to false
  EXPECT_TRUE(bridge->seek_complete_);
}

// SetVolume: both current_volume_ and new volume are audible (> 0),
// player_state_ = PLAYER_STARTED → no OnAudioStateChanged callback (L387-396).
TEST_F(OHOSMediaPlayerBridgeTests, SetVolume_both_audible_no_callback) {
  auto player = std::make_unique<MockPlayerAdapter>();
  MockPlayerAdapter* raw_player = player.get();
  EXPECT_CALL(*raw_player, SetVolume(_, _)).WillOnce(Return(0));
  bridge->player_ = std::move(player);
  bridge->prepared_ = true;
  bridge->current_volume_ = 0.5f;
  bridge->player_state_ =
      OHOS::NWeb::PlayerAdapter::PlayerStates::PLAYER_STARTED;
  EXPECT_CALL(*mock_client_, OnAudioStateChanged(_)).Times(0);
  bridge->SetVolume(0.8f, false);
  EXPECT_FLOAT_EQ(bridge->current_volume_, 0.8f);
}

// GetDuration: player_->GetDuration returns error (non-zero),
// time stays at -1, returns Milliseconds(-1) (L408-410).
TEST_F(OHOSMediaPlayerBridgeTests, GetDuration_error) {
  auto player = std::make_unique<MockPlayerAdapter>();
  MockPlayerAdapter* raw_player = player.get();
  EXPECT_CALL(*raw_player, GetDuration(_)).WillOnce(Return(-1));
  bridge->player_ = std::move(player);
  bridge->prepared_ = true;
  base::TimeDelta result = bridge->GetDuration();
  EXPECT_EQ(result, base::Milliseconds(-1));
}

// SetPlaybackSpeed: player_ is null → early return, no crash (L473).
TEST_F(OHOSMediaPlayerBridgeTests, SetPlaybackSpeed_null_player) {
  bridge->player_ = nullptr;
  bridge->SetPlaybackSpeed(OHOS::NWeb::PlaybackRateMode::SPEED_FORWARD_1_00_X);
  SUCCEED();
}

// OnSeekBack: player_ is null → early return (L440-441).
TEST_F(OHOSMediaPlayerBridgeTests, OnSeekBack_null_player) {
  bridge->player_ = nullptr;
  bridge->pending_seek_ = base::Milliseconds(1000);
  bridge->OnSeekBack(base::Milliseconds(0));
  // Should return early, seeking_back_complete_ stays false
  EXPECT_FALSE(bridge->seeking_back_complete_);
}

// OnSeekBack: pending_seek_ == 0 → early return (L440).
TEST_F(OHOSMediaPlayerBridgeTests, OnSeekBack_zero_pending_seek) {
  auto player = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(player);
  bridge->pending_seek_ = base::Milliseconds(0);
  bridge->OnSeekBack(base::Milliseconds(0));
  EXPECT_FALSE(bridge->seeking_back_complete_);
}

// OnSeekBack: !seek_complete_ → records current time (L443-448).
TEST_F(OHOSMediaPlayerBridgeTests, OnSeekBack_not_seek_complete) {
  auto player = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*player, GetCurrentTime(_)).WillOnce([](int32_t& time) {
    time = 500;
    return 0;
  });
  bridge->player_ = std::move(player);
  bridge->pending_seek_ = base::Milliseconds(1000);
  bridge->seek_complete_ = false;
  bridge->seeking_back_complete_ = false;
  bridge->OnSeekBack(base::Milliseconds(0));
  EXPECT_EQ(bridge->recording_seek_, base::Milliseconds(500));
  EXPECT_FALSE(bridge->seeking_back_complete_);
}

// OnSeekBack: seeking_back_complete_ already true → early return (L449-451).
TEST_F(OHOSMediaPlayerBridgeTests, OnSeekBack_already_seeking_back_complete) {
  auto player = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(player);
  bridge->pending_seek_ = base::Milliseconds(1000);
  bridge->seek_complete_ = true;
  bridge->seeking_back_complete_ = true;
  bridge->OnSeekBack(base::Milliseconds(0));
  // Should return early without changing recording_seek_
  EXPECT_TRUE(bridge->seeking_back_complete_);
}

// GetMediaTime: !player_ → returns pending_seek_ (L416-418).
TEST_F(OHOSMediaPlayerBridgeTests, GetMediaTime_null_player) {
  bridge->player_ = nullptr;
  bridge->pending_seek_ = base::Milliseconds(5000);
  base::TimeDelta result = bridge->GetMediaTime();
  EXPECT_EQ(result, base::Milliseconds(5000));
}

// GetMediaTime: !prepared_ → returns pending_seek_ (L416-418).
TEST_F(OHOSMediaPlayerBridgeTests, GetMediaTime_not_prepared) {
  auto player = std::make_unique<MockPlayerAdapter>();
  bridge->player_ = std::move(player);
  bridge->prepared_ = false;
  bridge->pending_seek_ = base::Milliseconds(3000);
  base::TimeDelta result = bridge->GetMediaTime();
  EXPECT_EQ(result, base::Milliseconds(3000));
}

// ---- Phase 3 — HLS proxy download & surface continuation branches ----

// Initialize: blob URL is rejected before any player is created. A real
// GURL is used because assigning a MockGURL to the GURL member slices the
// mock overrides away.
TEST_F(OHOSMediaPlayerBridgeTests, Initialize_BlobScheme) {
  bridge->url_ = GURL("blob:https://example.org/demo");
  EXPECT_EQ(bridge->Initialize(), -1);
  task_environment_.RunUntilIdle();
  EXPECT_FALSE(bridge->player_);
}

// SetMediaProxyEnabled stores the flag; should not affect anything else.
TEST_F(OHOSMediaPlayerBridgeTests, SetMediaProxyEnabled_SetsFlag) {
  EXPECT_FALSE(bridge->media_proxy_enabled_);
  bridge->SetMediaProxyEnabled(true);
  EXPECT_TRUE(bridge->media_proxy_enabled_);
  bridge->SetMediaProxyEnabled(false);
  EXPECT_FALSE(bridge->media_proxy_enabled_);
}

// ShouldUseProxyDownload: all three combinations of the && at L114.
TEST_F(OHOSMediaPlayerBridgeTests, ShouldUseProxyDownload_001) {
  bridge->SetNativeWindowSurface(5);
  EXPECT_FALSE(bridge->ShouldUseProxyDownload());
}

TEST_F(OHOSMediaPlayerBridgeTests, ShouldUseProxyDownload_002) {
  bridge->SetMediaProxyEnabled(true);
  EXPECT_EQ(bridge->native_window_id_, -1);
  EXPECT_FALSE(bridge->ShouldUseProxyDownload());
}

TEST_F(OHOSMediaPlayerBridgeTests, ShouldUseProxyDownload_003) {
  bridge->SetMediaProxyEnabled(true);
  bridge->SetNativeWindowSurface(5);
  EXPECT_TRUE(bridge->ShouldUseProxyDownload());
}

// NotifyProxyTaintChanged: both client branches of L128-134.
TEST_F(OHOSMediaPlayerBridgeTests, NotifyProxyTaintChanged_WithClient) {
  auto client = std::make_unique<MockClientHls>();
  EXPECT_CALL(*client, OnProxyDownloadTaintChanged(true)).Times(1);
  EXPECT_CALL(*client, OnProxyDownloadTaintChanged(false)).Times(1);
  bridge->client_ = client.get();
  bridge->NotifyProxyTaintChanged(true);
  bridge->NotifyProxyTaintChanged(false);
}

TEST_F(OHOSMediaPlayerBridgeTests, NotifyProxyTaintChanged_NullClient) {
  bridge->client_ = nullptr;
  bridge->NotifyProxyTaintChanged(true);  // no crash, warning path
  SUCCEED();
}

// CreateProxyDownloadManager: with and without a client (L117-126).
TEST_F(OHOSMediaPlayerBridgeTests, CreateProxyDownloadManager_WithClient) {
  bridge->task_runner_ = base::SingleThreadTaskRunner::GetCurrentDefault();
  auto client = std::make_unique<MockClientHls>();
  EXPECT_CALL(*client, GetURLLoaderFactory())
      .WillOnce(Return(scoped_refptr<network::SharedURLLoaderFactory>()));
  EXPECT_CALL(*client, GetDevToolsNetworkEventSink()).WillOnce(Return(nullptr));
  bridge->client_ = client.get();
  bridge->CreateProxyDownloadManager();
  EXPECT_NE(bridge->download_manager_, nullptr);
}

TEST_F(OHOSMediaPlayerBridgeTests, CreateProxyDownloadManager_NullClient) {
  bridge->task_runner_ = base::SingleThreadTaskRunner::GetCurrentDefault();
  bridge->client_ = nullptr;
  bridge->CreateProxyDownloadManager();
  EXPECT_NE(bridge->download_manager_, nullptr);
}

// OnCookiesRetrieved deferred-prepare: proxy path taken (native_window_id_
// valid + proxy enabled) but both SetMediaSourceHeaderForHls and SetSource
// fail -> "SetPlayerSourceHeader error" early return, download manager created.
TEST_F(OHOSMediaPlayerBridgeTests, OnCookiesRetrieved_ProxyPath_AllFail) {
  std::string cookies = "test";
  auto mock_resource_getter_ = new MockMediaResourceGetter();
  EXPECT_CALL(*mock_resource_getter_, GetAuthCredentials(_, _)).Times(1);
  auto client = std::make_unique<MockClientHls>();
  EXPECT_CALL(*client, GetMediaResourceGetter())
      .WillRepeatedly(Return(mock_resource_getter_));
  EXPECT_CALL(*client, GetURLLoaderFactory())
      .WillOnce(Return(scoped_refptr<network::SharedURLLoaderFactory>()));
  bridge->client_ = client.get();
  bridge->task_runner_ = base::SingleThreadTaskRunner::GetCurrentDefault();
  bridge->should_prepare_on_retrieved_cookies_ = true;
  bridge->SetMediaProxyEnabled(true);
  bridge->SetNativeWindowSurface(5);
  auto mock = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock, SetMediaSourceHeaderForHls(_, _, _)).WillOnce(Return(1));
  // GURL::spec() adds a trailing slash: "http://example.com/". The matcher
  // must match it, otherwise gmock's default return value 0 would make the
  // bridge fall through to SetPlayerSurface -> GpuProcessHost::Get() which
  // hard-crashes in the UT process.
  EXPECT_CALL(*mock, SetSource(StrEq("http://example.com/")))
      .WillOnce(Return(1));
  bridge->player_ = std::move(mock);
  testing::internal::CaptureStderr();
  bridge->OnCookiesRetrieved(cookies);
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find("SetPlayerSourceHeader error:ret="),
            std::string::npos);
  EXPECT_NE(bridge->download_manager_, nullptr);
  delete mock_resource_getter_;
  mock_resource_getter_ = nullptr;
}

// NOTE: the proxy-path success branches (SetMediaSourceHeaderForHls OK or the
// SetSource fallback OK) always fall through to SetPlayerSurface(), whose
// GpuProcessHost::Get() call hard-crashes in the UT process (no browser
// scaffolding). These branches are therefore not coverable here; see the UT
// report for details.

// Prepare: proxy path (non-file URL, proxy enabled, window id set) creates the
// download manager and calls SetMediaSourceHeaderForHls on the real adapter.
TEST_F(OHOSMediaPlayerBridgeTests, Prepare_ProxyDownloadPath) {
  bridge->player_ = nullptr;
  bridge->task_runner_ = base::SingleThreadTaskRunner::GetCurrentDefault();
  MockGURL url;
  bridge->url_ = url;
  EXPECT_CALL(url, SchemeIsBlob()).WillRepeatedly(Return(false));
  EXPECT_CALL(url, SchemeIsFile()).WillRepeatedly(Return(false));
  bridge->pending_retrieve_cookies_ = false;
  bridge->SetMediaProxyEnabled(true);
  bridge->SetNativeWindowSurface(5);
  bridge->Prepare();
  task_environment_.RunUntilIdle();
  EXPECT_TRUE(bridge->player_);
  EXPECT_NE(bridge->download_manager_, nullptr);
  EXPECT_FALSE(bridge->should_prepare_on_retrieved_cookies_);
}

// OnSurfaceIdForSurface: player_ null -> early return (L316-319).
TEST_F(OHOSMediaPlayerBridgeTests, OnSurfaceIdForSurface_PlayerNull) {
  bridge->player_ = nullptr;
  testing::internal::CaptureStderr();
  bridge->OnSurfaceIdForSurface("12345");
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find("OnSurfaceIdForSurface: player is null"),
            std::string::npos);
}

// OnSurfaceIdForSurface: surface id string is not a number -> parse failure
// (L324-327).
TEST_F(OHOSMediaPlayerBridgeTests, OnSurfaceIdForSurface_InvalidString) {
  auto mock = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock, SetVideoSurfaceNew(_)).Times(0);
  EXPECT_CALL(*mock, PrepareAsync()).Times(0);
  bridge->player_ = std::move(mock);
  testing::internal::CaptureStderr();
  bridge->OnSurfaceIdForSurface("not-a-number");
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find("invalid surface_id_string"), std::string::npos);
}

// OnSurfaceIdForSurface: numeric but bogus surface id -> native window
// creation fails in the unit-test environment (L330-335).
TEST_F(OHOSMediaPlayerBridgeTests, OnSurfaceIdForSurface_CreateWindowFails) {
  auto mock = std::make_unique<MockPlayerAdapter>();
  EXPECT_CALL(*mock, SetVideoSurfaceNew(_)).Times(0);
  EXPECT_CALL(*mock, PrepareAsync()).Times(0);
  bridge->player_ = std::move(mock);
  testing::internal::CaptureStderr();
  bridge->OnSurfaceIdForSurface("999999999");
  std::string log_output = testing::internal::GetCapturedStderr();
  ASSERT_NE(log_output.find("CreateNativeWindowFromSurfaceId failed"),
            std::string::npos);
}

// NOTE: SetPlayerSurface's GpuProcessHost::Get() branch (valid window id,
// valid player) cannot be exercised in the UT process: with no browser
// scaffolding the call hard-crashes before any log is emitted. Covered
// branches here: player null (SetPlayerSurface_004) and invalid window id
// (SetPlayerSurface_003).
