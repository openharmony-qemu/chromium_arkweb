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

namespace blink {

template <typename T>
auto ArkWebHasPipEnableDoneCb(int)
    -> decltype(std::declval<T&>().PipEnable(true, base::OnceClosure()),
                char());

template <typename T>
long ArkWebHasPipEnableDoneCb(...);

template <typename T>
auto ArkWebSurfaceCBHasDoneCb(int)
    -> decltype(media::SurfaceCreatedCB(
                    base::BindRepeating([](int, base::OnceClosure) {})),
                char());

template <typename T>
long ArkWebSurfaceCBHasDoneCb(...);

template <typename T>
media::SurfaceCreatedCB ArkWebMakeSurfaceCreatedCB(bool* called) {
  if constexpr (sizeof(ArkWebSurfaceCBHasDoneCb<T>(0)) == sizeof(char)) {
    return base::BindRepeating(
        [](bool* called, int widget_id, base::OnceClosure done_cb) {
          *called = true;
          if (done_cb) {
            std::move(done_cb).Run();
          }
        },
        called);
  } else {
    return base::BindRepeating([](bool* called, int widget_id) { *called = true; },
                               called);
  }
}

template <typename T>
void ArkWebCallPipEnable(T* ext,
                         bool enable,
                         base::OnceClosure done_cb,
                         bool* done_called) {
  if constexpr (sizeof(ArkWebHasPipEnableDoneCb<T>(0)) == sizeof(char)) {
    ext->PipEnable(enable, std::move(done_cb));
  } else {
    ext->PipEnable(enable);
    if (done_cb) {
      std::move(done_cb).Run();
    }
    if (done_called) {
      *done_called = true;
    }
  }
}

#if BUILDFLAG(ARKWEB_CUSTOM_VIDEO_PLAYER)
TEST_F(WebMediaPlayerImplTest, ExtTestOnNativeTextureCreatedWithNullBridge) {
  InitializeWebMediaPlayerImpl();
  int test_native_texture_id = 1;
  bool callback_called = false;
  gfx::Rect received_rect;
  media::Renderer::OnGetRectCallback test_callback = base::BindRepeating(
      [](bool* called, gfx::Rect* rect, const gfx::Rect& r) {},
      &callback_called, &received_rect);
  wmpi_->AsWebMediaPlayerImplExt()->OnNativeTextureCreated(
      test_native_texture_id, test_callback);
  EXPECT_EQ(wmpi_->native_texture_id_, test_native_texture_id);
}

TEST_F(WebMediaPlayerImplTest, ExtTestOnNativeTextureCreatedWithBridge) {
  InitializeWebMediaPlayerImpl();
  int test_native_texture_id = 1;
  bool callback_called = false;
  gfx::Rect received_rect;
  media::Renderer::OnGetRectCallback test_callback = base::BindRepeating(
      [](bool* called, gfx::Rect* rect, const gfx::Rect& r) {},
      &callback_called, &received_rect);

  auto surface_layer_bridge =
      std::make_unique<NiceMock<MockSurfaceLayerBridge>>();
  auto* surface_layer_bridge_ptr = surface_layer_bridge.get();
  scoped_refptr<cc::Layer> layer = cc::Layer::Create();
  EXPECT_CALL(*surface_layer_bridge, GetSurfaceId())
      .WillRepeatedly(ReturnRef(surface_id_));
  EXPECT_CALL(*surface_layer_bridge, GetCcLayer())
      .WillRepeatedly(Return(layer.get()));
  wmpi_->bridge_ = std::move(surface_layer_bridge);
  wmpi_->AsWebMediaPlayerImplExt()->OnNativeTextureCreated(
      test_native_texture_id, test_callback);
  EXPECT_EQ(wmpi_->native_texture_id_, test_native_texture_id);
}

TEST_F(WebMediaPlayerImplTest, ExtTestDoReloadForRemotingScheme1) {
  auto mock_demuxer = std::make_unique<NiceMock<media::MockDemuxer>>();
  InitializeWebMediaPlayerImpl(std::move(mock_demuxer));
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->DoReloadForPrimitive());
  EXPECT_EQ(wmpi_->demuxer_manager_->GetDataSourceForTesting(), nullptr);
}

TEST_F(WebMediaPlayerImplTest, ExtTestDoReloadForRemotingScheme2) {
  InitializeWebMediaPlayerImpl();
  wmpi_->demuxer_manager_->SetLoadedUrl(GURL("media-remoting:test-video"));
  auto data_source = std::make_unique<media::MemoryDataSource>("test data");
  wmpi_->demuxer_manager_->data_source_ = std::move(data_source);
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->DoReloadForPrimitive());
}

TEST_F(WebMediaPlayerImplTest, ExtTestDoReloadForRemotingScheme3) {
  InitializeWebMediaPlayerImpl();
  SetLoadType(WebMediaPlayer::kLoadTypeMediaSource);
  EXPECT_EQ(wmpi_->load_type_, WebMediaPlayer::kLoadTypeMediaSource);
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->DoReloadForPrimitive());
}

TEST_F(WebMediaPlayerImplTest, ExtTestDoReloadForRemotingScheme4) {
  auto mock_demuxer = std::make_unique<NiceMock<media::MockDemuxer>>();
  InitializeWebMediaPlayerImpl(std::move(mock_demuxer));
  SetLoadType(WebMediaPlayer::kLoadTypeMediaSource);
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->DoReloadForPrimitive());
  EXPECT_EQ(wmpi_->demuxer_manager_->GetDataSourceForTesting(), nullptr);
}

TEST_F(WebMediaPlayerImplTest, ExtTestDoReloadForRemotingScheme5) {
  auto mock_demuxer = std::make_unique<NiceMock<media::MockDemuxer>>();
  InitializeWebMediaPlayerImpl(std::move(mock_demuxer));
  wmpi_->demuxer_manager_->SetLoadedUrl(GURL("media-remoting:test-video"));
  auto data_source = std::make_unique<media::MemoryDataSource>("test data");
  wmpi_->demuxer_manager_->data_source_ = std::move(data_source);
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->DoReloadForPrimitive());
  EXPECT_NE(wmpi_->demuxer_manager_->GetDataSourceForTesting(), nullptr);
}

TEST_F(WebMediaPlayerImplTest, ExtTestDoReloadForRemotingScheme6) {
  InitializeWebMediaPlayerImpl();
  SetLoadType(WebMediaPlayer::kLoadTypeMediaSource);
  wmpi_->demuxer_manager_->SetLoadedUrl(GURL("media-remoting:test-video"));
  auto data_source = std::make_unique<media::MemoryDataSource>("test data");
  wmpi_->demuxer_manager_->data_source_ = std::move(data_source);
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->DoReloadForPrimitive());
  EXPECT_NE(wmpi_->demuxer_manager_->GetDataSourceForTesting(), nullptr);
}

TEST_F(WebMediaPlayerImplTest, ExtTestDoReloadForDataScheme1) {
  InitializeWebMediaPlayerImpl();
  wmpi_->demuxer_manager_->SetLoadedUrl(
      GURL("data:text/plain;base64,SGVsbG8sIFdvcmxkIQ=="));
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->DoReloadForPrimitive());
  EXPECT_NE(wmpi_->demuxer_manager_->GetDataSourceForTesting(), nullptr);
}

TEST_F(WebMediaPlayerImplTest, ExtTestDoReloadForDataScheme2) {
  InitializeWebMediaPlayerImpl();
  wmpi_->demuxer_manager_->SetLoadedUrl(GURL("data:"));
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->DoReloadForPrimitive());
  EXPECT_EQ(wmpi_->demuxer_manager_->GetDataSourceForTesting(), nullptr);
}

TEST_F(WebMediaPlayerImplTest, ExtTestDoReloadForDataScheme4) {
  InitializeWebMediaPlayerImpl();
  wmpi_->demuxer_manager_->SetLoadedUrl(GURL("data:,"));
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->DoReloadForPrimitive());
  EXPECT_EQ(wmpi_->demuxer_manager_->GetDataSourceForTesting(), nullptr);
}

TEST_F(WebMediaPlayerImplTest, ExtTestOnLayerRectChange) {
  InitializeWebMediaPlayerImpl();
  int test_native_texture_id = 1;
  bool callback_called = false;
  gfx::Rect received_rect;
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->OnLayerRectChange(received_rect));

  media::Renderer::OnGetRectCallback test_callback = base::BindRepeating(
      [](bool* called, gfx::Rect* rect, const gfx::Rect& r) {},
      &callback_called, &received_rect);

  wmpi_->AsWebMediaPlayerImplExt()->OnNativeTextureCreated(
      test_native_texture_id, test_callback);
  EXPECT_EQ(wmpi_->native_texture_id_, test_native_texture_id);
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->OnLayerRectChange(received_rect));
}

#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
TEST_F(WebMediaPlayerImplTest, ExtTestOnSurfaceRequested) {
  InitializeWebMediaPlayerImpl();
  bool callback_called = false;
  media::SurfaceCreatedCB surface_callback =
      ArkWebMakeSurfaceCreatedCB<void>(&callback_called);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->SetVideoSurface(1));
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->OnSurfaceRequested(
      surface_callback, true, ""));
  EXPECT_TRUE(callback_called);
  callback_called = false;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->SetVideoSurface(0));
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->OnSurfaceRequested(
      surface_callback, true, ""));
  EXPECT_TRUE(callback_called);
}

TEST_F(WebMediaPlayerImplTest, ExtTestSetVideoSurface) {
  InitializeWebMediaPlayerImpl();
  SetPaused(true);
  SetSeeking(true);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->SetVideoSurface(1));
  EXPECT_EQ(wmpi_->video_surface_id_, 1);

  SetPaused(true);
  SetSeeking(false);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->SetVideoSurface(2));
  EXPECT_EQ(wmpi_->video_surface_id_, 2);

  SetPaused(false);
  SetSeeking(true);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->SetVideoSurface(3));
  EXPECT_EQ(wmpi_->video_surface_id_, 3);

  SetPaused(false);
  SetSeeking(false);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->SetVideoSurface(4));
  EXPECT_EQ(wmpi_->video_surface_id_, 4);
}
#endif  // BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
#endif  // ARKWEB_CUSTOM_VIDEO_PLAYER

#if BUILDFLAG(ARKWEB_PIP)
TEST_F(WebMediaPlayerImplTest, ExtTestPipEnable) {
  InitializeWebMediaPlayerImpl();
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->PipEnable(false));
  auto& original_pipeline_controller_ref = wmpi_->pipeline_controller_;
  auto original_pipeline_controller =
      std::move(original_pipeline_controller_ref);
  std::unique_ptr<media::PipelineController> pipeline_controller = nullptr;
  wmpi_->pipeline_controller_ = std::move(pipeline_controller);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->PipEnable(false));
  wmpi_->pipeline_controller_ = std::move(original_pipeline_controller);
}
#endif  // ARKWEB_PIP

#if BUILDFLAG(ARKWEB_MEDIA_DMABUF)
TEST_F(WebMediaPlayerImplTest, ExtTestRecycleDmaBuffer1) {
  InitializeWebMediaPlayerImpl();

  delegate_.SetPageHiddenForTesting(true);
  delegate_.SetFrameHiddenForTesting(true);
  wmpi_->should_pause_when_frame_is_hidden_ = true;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());

  delegate_.SetPageHiddenForTesting(true);
  delegate_.SetFrameHiddenForTesting(false);
  wmpi_->should_pause_when_frame_is_hidden_ = false;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());

  delegate_.SetPageHiddenForTesting(true);
  delegate_.SetFrameHiddenForTesting(true);
  wmpi_->should_pause_when_frame_is_hidden_ = false;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());

  delegate_.SetPageHiddenForTesting(true);
  delegate_.SetFrameHiddenForTesting(false);
  wmpi_->should_pause_when_frame_is_hidden_ = true;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());

  delegate_.SetPageHiddenForTesting(false);
  delegate_.SetFrameHiddenForTesting(true);
  wmpi_->should_pause_when_frame_is_hidden_ = true;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());

  delegate_.SetPageHiddenForTesting(false);
  delegate_.SetFrameHiddenForTesting(true);
  wmpi_->should_pause_when_frame_is_hidden_ = false;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());

  delegate_.SetPageHiddenForTesting(false);
  delegate_.SetFrameHiddenForTesting(false);
  wmpi_->should_pause_when_frame_is_hidden_ = true;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());

  delegate_.SetPageHiddenForTesting(false);
  delegate_.SetFrameHiddenForTesting(false);
  wmpi_->should_pause_when_frame_is_hidden_ = false;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());
}

TEST_F(WebMediaPlayerImplTest, ExtTestRecycleDmaBuffer2) {
  InitializeWebMediaPlayerImpl();
  delegate_.SetPageHiddenForTesting(true);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());
  wmpi_->is_flinging_ = true;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());
}

TEST_F(WebMediaPlayerImplTest, ExtTestRecycleDmaBuffer3) {
  InitializeWebMediaPlayerImpl();
  delegate_.SetPageHiddenForTesting(false);
  SetPaused(true);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());
  SetPaused(false);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());
}

TEST_F(WebMediaPlayerImplTest, ExtTestIsDmaBufferRecycleEnabled) {
  InitializeWebMediaPlayerImpl();
  wmpi_->AsWebMediaPlayerImplExt()->SetDmaBufferSeekState(true);
  EXPECT_TRUE(wmpi_->AsWebMediaPlayerImplExt()->IsDmaBufferRecycleEnabled());
  wmpi_->AsWebMediaPlayerImplExt()->SetDmaBufferSeekState(false);
  EXPECT_FALSE(wmpi_->AsWebMediaPlayerImplExt()->IsDmaBufferRecycleEnabled());
}

TEST_F(WebMediaPlayerImplTest, ExtTestResumeDmaBuffer1) {
  InitializeWebMediaPlayerImpl();
  auto& original_pipeline_controller_ref = wmpi_->pipeline_controller_;
  auto original_pipeline_controller =
      std::move(original_pipeline_controller_ref);
  std::unique_ptr<media::PipelineController> pipeline_controller = nullptr;
  wmpi_->pipeline_controller_ = std::move(pipeline_controller);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->ResumeDmaBuffer());
  wmpi_->pipeline_controller_ = std::move(original_pipeline_controller);
  EXPECT_EQ(wmpi_->AsWebMediaPlayerImplExt()->dma_state_,
            WebMediaPlayerImpl::kHaveExist);
}

TEST_F(WebMediaPlayerImplTest, ExtTestResumeDmaBuffer2) {
  InitializeWebMediaPlayerImpl();
  wmpi_->AsWebMediaPlayerImplExt()->dma_state_ = WebMediaPlayerImpl::kHaveExist;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->ResumeDmaBuffer());

  wmpi_->AsWebMediaPlayerImplExt()->dma_state_ =
      WebMediaPlayerImpl::kHaveRecycled;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->ResumeDmaBuffer());
  EXPECT_EQ(wmpi_->AsWebMediaPlayerImplExt()->dma_state_,
            WebMediaPlayerImpl::kHaveExist);
}
#endif  // ARKWEB_MEDIA_DMABUF

#if BUILDFLAG(ARKWEB_BFCACHE)
TEST_F(WebMediaPlayerImplTest, ExtTestMediaResumeFromBFCachePage) {
  InitializeWebMediaPlayerImpl();
  EXPECT_CALL(client_, ResumePlayback()).Times(3);

  EXPECT_CALL(client_, IsMediaResumeFromBFCachePage())
      .WillRepeatedly(Return(false));
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->MediaResumeFromBFCachePage(true));

  EXPECT_CALL(client_, IsMediaResumeFromBFCachePage())
      .WillRepeatedly(Return(true));
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->MediaResumeFromBFCachePage(true));

  EXPECT_CALL(client_, IsMediaResumeFromBFCachePage())
      .WillRepeatedly(Return(false));
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->MediaResumeFromBFCachePage(false));

  EXPECT_CALL(client_, IsMediaResumeFromBFCachePage())
      .WillRepeatedly(Return(true));
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->MediaResumeFromBFCachePage(false));
}
#endif  // BUILDFLAG(ARKWEB_BFCACHE)

#if BUILDFLAG(ARKWEB_MEDIA_CAPABILITIES_ENHANCE)
TEST_F(WebMediaPlayerImplTest, ExtTestGetMimeType) {
  InitializeWebMediaPlayerImpl();
  wmpi_->demuxer_manager_->SetLoadedUrl(GURL("media-remoting:test-video"));
  auto data_source = std::make_unique<media::MemoryDataSource>("test data");
  wmpi_->demuxer_manager_->data_source_ = std::move(data_source);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->GetMimeType());
}

TEST_F(WebMediaPlayerImplTest, ExtTestUsingMediaPlayer) {
  InitializeWebMediaPlayerImpl();
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->UsingMediaPlayer());
}

TEST_F(WebMediaPlayerImplTest, ExtTestGetPlayedTime) {
  InitializeWebMediaPlayerImpl();
  wmpi_->AsWebMediaPlayerImplExt()->total_play_time_ = 1234;
  EXPECT_EQ(wmpi_->AsWebMediaPlayerImplExt()->GetPlayedTime(), 1234);
  EXPECT_EQ(wmpi_->AsWebMediaPlayerImplExt()->total_play_time_, 0);
}

TEST_F(WebMediaPlayerImplTest, ExtTestPipelineStatus) {
  InitializeWebMediaPlayerImpl();
  wmpi_->AsWebMediaPlayerImplExt()->SetPipelineStatus(
      media::PIPELINE_ERROR_DECODE);
  EXPECT_EQ(wmpi_->AsWebMediaPlayerImplExt()->GetPipelineStatus(),
            media::PIPELINE_ERROR_DECODE);
}

TEST_F(WebMediaPlayerImplTest, ExtTestWebURLErrorReason) {
  InitializeWebMediaPlayerImpl();
  wmpi_->AsWebMediaPlayerImplExt()->OnWebURLError(-2);
  EXPECT_EQ(wmpi_->AsWebMediaPlayerImplExt()->GetWebURLErrorReason(), -2);
}

TEST_F(WebMediaPlayerImplTest, ExtTestGetFreezeTime) {
  InitializeWebMediaPlayerImpl();
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->GetFreezeTime());
}

TEST_F(WebMediaPlayerImplTest, ExtTestGetMediaInfoWithEmptyDemuxerManager) {
  InitializeWebMediaPlayerImpl();
  auto* ext = wmpi_->AsWebMediaPlayerImplExt();
  EXPECT_TRUE(ext->GetMimeType().IsEmpty());
  EXPECT_EQ(ext->GetByteRate(), 0);
  EXPECT_EQ(ext->GetFileSize(), 0);
  EXPECT_TRUE(ext->GetVideoCodecs().empty());
  EXPECT_TRUE(ext->GetAudioCodecs().empty());
}

TEST_F(WebMediaPlayerImplTest, ExtTestOnHiddenVideoReport) {
  InitializeWebMediaPlayerImpl();
  delegate_.SetPageHiddenForTesting(true);
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->OnHiddenVideoReport(true));
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->OnHiddenVideoReport(false));
}
#endif  // ARKWEB_MEDIA_CAPABILITIES_ENHANCE

#if BUILDFLAG(ARKWEB_CUSTOM_VIDEO_PLAYER)
TEST_F(WebMediaPlayerImplTest, ExtTestUpdateClientState) {
  InitializeWebMediaPlayerImpl();
  auto* ext = wmpi_->AsWebMediaPlayerImplExt();
  ASSERT_NO_FATAL_FAILURE(ext->UpdatePlaybackStatus(1));
  ASSERT_NO_FATAL_FAILURE(ext->UpdateVolume(0.5));
  ASSERT_NO_FATAL_FAILURE(ext->UpdateMuted(true));
  ASSERT_NO_FATAL_FAILURE(ext->UpdatePlaybackRate(2.0));
}

TEST_F(WebMediaPlayerImplTest, ExtTestIsMediaPlayerShown) {
  InitializeWebMediaPlayerImpl();
  delegate_.SetPageHiddenForTesting(false);
  EXPECT_TRUE(wmpi_->AsWebMediaPlayerImplExt()->IsMediaPlayerShown());
  delegate_.SetPageHiddenForTesting(true);
  EXPECT_FALSE(wmpi_->AsWebMediaPlayerImplExt()->IsMediaPlayerShown());
}

TEST_F(WebMediaPlayerImplTest, ExtTestIsUsingCustomRenderer) {
  InitializeWebMediaPlayerImpl();
  wmpi_->should_create_custom_renderer_ = true;
  EXPECT_TRUE(wmpi_->AsWebMediaPlayerImplExt()->IsUsingCustomRenderer());
  wmpi_->should_create_custom_renderer_ = false;
  EXPECT_FALSE(wmpi_->AsWebMediaPlayerImplExt()->IsUsingCustomRenderer());
}

TEST_F(WebMediaPlayerImplTest, ExtTestSetInitialPreload) {
  InitializeWebMediaPlayerImpl();
  wmpi_->AsWebMediaPlayerImplExt()->SetInitialPreload(2);
  EXPECT_EQ(wmpi_->initial_preload_, 2u);
}
#endif  // ARKWEB_CUSTOM_VIDEO_PLAYER

#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
TEST_F(WebMediaPlayerImplTest, ExtTestOnLayerBoundsChange) {
  InitializeWebMediaPlayerImpl();
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->OnLayerBoundsChange(
      gfx::Rect(1, 2, 3, 4)));
}

TEST_F(WebMediaPlayerImplTest, ExtTestSaveLastFrameTimeStamp) {
  InitializeWebMediaPlayerImpl();
  EXPECT_CALL(*compositor_, GetCurrentFrameOnAnyThread())
      .WillOnce(Return(nullptr));
  wmpi_->AsWebMediaPlayerImplExt()->SaveLastFrameTimeStamp();
  EXPECT_EQ(wmpi_->last_frame_timestamp_, -1);
}

TEST_F(WebMediaPlayerImplTest, ExtTestSetRenderVideoViewCustomDisabled) {
  InitializeWebMediaPlayerImpl();
  ASSERT_NO_FATAL_FAILURE(
      wmpi_->AsWebMediaPlayerImplExt()->SetRenderVideoView(true));
}

TEST_F(WebMediaPlayerImplTest, ExtTestSupportVideoSurface) {
  InitializeWebMediaPlayerImpl();
  auto* ext = wmpi_->AsWebMediaPlayerImplExt();
  ext->OnVideoDecoderChanaged(true, "H264");
  EXPECT_TRUE(ext->SupportVideoSurface());
  ext->OnVideoDecoderChanaged(false, "H264");
  EXPECT_FALSE(ext->SupportVideoSurface());
}

TEST_F(WebMediaPlayerImplTest, ExtTestOnVideoDecoderChanaged) {
  InitializeWebMediaPlayerImpl();
  wmpi_->AsWebMediaPlayerImplExt()->OnVideoDecoderChanaged(true, "H264");
  EXPECT_TRUE(wmpi_->support_video_surface_);
}

TEST_F(WebMediaPlayerImplTest, ExtTestOnSurfaceRequestedNoSurfaceSupport) {
  InitializeWebMediaPlayerImpl();
  wmpi_->video_surface_id_ = 5;
  bool callback_called = false;
  media::SurfaceCreatedCB surface_callback =
      ArkWebMakeSurfaceCreatedCB<void>(&callback_called);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->OnSurfaceRequested(
      surface_callback, false, "software"));
  EXPECT_FALSE(callback_called);
  EXPECT_FALSE(wmpi_->support_video_surface_);
}

TEST_F(WebMediaPlayerImplTest, ExtTestSetVideoSurfaceHiddenWhenPaused) {
  InitializeWebMediaPlayerImpl();
  SetPaused(true);
  SetSeeking(false);
  wmpi_->has_page_hidden_when_paused_ = true;
  wmpi_->last_frame_timestamp_ = 1000;
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->SetVideoSurface(1));
  EXPECT_FALSE(wmpi_->has_page_hidden_when_paused_);
  EXPECT_EQ(wmpi_->last_frame_timestamp_, -1);
}
#endif  // ARKWEB_VIDEO_ASSISTANT

#if BUILDFLAG(ARKWEB_MEDIA_POLICY)
TEST_F(WebMediaPlayerImplTest, ExtTestIsFrameHidden) {
  InitializeWebMediaPlayerImpl();
  delegate_.SetPageHiddenForTesting(true);
  EXPECT_TRUE(wmpi_->AsWebMediaPlayerImplExt()->IsFrameHidden());
  delegate_.SetPageHiddenForTesting(false);
  EXPECT_FALSE(wmpi_->AsWebMediaPlayerImplExt()->IsFrameHidden());
}
#endif  // ARKWEB_MEDIA_POLICY

#if BUILDFLAG(ARKWEB_PIP)
TEST_F(WebMediaPlayerImplTest, ExtTestPipEnableTrueWithDoneCallback) {
  InitializeWebMediaPlayerImpl();
  bool done_called = false;
  ArkWebCallPipEnable(wmpi_.get(), true,
                      base::BindOnce([](bool* done) { *done = true; },
                                     &done_called),
                      &done_called);
  CycleThreads();
  EXPECT_TRUE(done_called);
  EXPECT_TRUE(wmpi_->pip_enabled_);
}

TEST_F(WebMediaPlayerImplTest, ExtTestPipEnableSkipSurfaceRecover) {
  InitializeWebMediaPlayerImpl();
  wmpi_->skip_surface_recover_ = true;
  bool done_called = false;
  ArkWebCallPipEnable(wmpi_.get(), false,
                      base::BindOnce([](bool* done) { *done = true; },
                                     &done_called),
                      &done_called);
  CycleThreads();
  EXPECT_TRUE(done_called);
  EXPECT_FALSE(wmpi_->skip_surface_recover_);
}

TEST_F(WebMediaPlayerImplTest, ExtTestPipEnableSurfaceRecover) {
  InitializeWebMediaPlayerImpl();
  bool surface_called = false;
  wmpi_->surface_created_cb_ = ArkWebMakeSurfaceCreatedCB<void>(&surface_called);
  bool done_called = false;
  ArkWebCallPipEnable(wmpi_.get(), false,
                      base::BindOnce([](bool* done) { *done = true; },
                                     &done_called),
                      &done_called);
  CycleThreads();
  EXPECT_TRUE(surface_called);
  EXPECT_TRUE(done_called);
  EXPECT_EQ(wmpi_->video_surface_id_, -1);
}
#endif  // ARKWEB_PIP

#if BUILDFLAG(ARKWEB_MEDIA_DMABUF) && BUILDFLAG(ARKWEB_MEDIA_MEMORY_PRESSURE)
TEST_F(WebMediaPlayerImplTest, ExtTestRecycleDmaBufferLowPressure) {
  InitializeWebMediaPlayerImpl();
  wmpi_->AsWebMediaPlayerImplExt()->NotifyMemoryLevel(
      base::MemoryPressureListener::MEMORY_PRESSURE_LEVEL_NONE);
  delegate_.SetPageHiddenForTesting(true);
  SetPaused(true);
  ASSERT_NO_FATAL_FAILURE(wmpi_->AsWebMediaPlayerImplExt()->RecycleDmaBuffer());
}

TEST_F(WebMediaPlayerImplTest, ExtTestNotifyMemoryLevel) {
  InitializeWebMediaPlayerImpl();
  wmpi_->AsWebMediaPlayerImplExt()->NotifyMemoryLevel(
      base::MemoryPressureListener::MEMORY_PRESSURE_LEVEL_MODERATE);
  EXPECT_EQ(wmpi_->AsWebMediaPlayerImplExt()->memory_pressure_level_,
            base::MemoryPressureListener::MEMORY_PRESSURE_LEVEL_MODERATE);
}
#endif  // ARKWEB_MEDIA_DMABUF && ARKWEB_MEDIA_MEMORY_PRESSURE

#if BUILDFLAG(ARKWEB_MEDIA_HLS)
TEST_F(WebMediaPlayerImplTest, ExtTestOnHlsBrowserTaintChanged) {
  InitializeWebMediaPlayerImpl();
  ASSERT_NE(wmpi_->demuxer_manager_, nullptr);
  wmpi_->AsWebMediaPlayerImplExt()->OnHlsBrowserTaintChanged(true);
  EXPECT_TRUE(
      wmpi_->demuxer_manager_->hls_browser_would_taint_origin_.load());
  wmpi_->AsWebMediaPlayerImplExt()->OnHlsBrowserTaintChanged(false);
  EXPECT_FALSE(
      wmpi_->demuxer_manager_->hls_browser_would_taint_origin_.load());
}
#endif  // ARKWEB_MEDIA_HLS

}  // namespace blink
