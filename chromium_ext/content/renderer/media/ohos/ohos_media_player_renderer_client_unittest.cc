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
#include "ohos_sdk/openharmony/native/llvm/bin/../include/libcxx-ohos/include/c++/v1/__ranges/lazy_split_view.h"
// clang-format off
#define private public
#include "content/renderer/media/ohos/ohos_media_player_renderer_client.h"
#undef private
// clang-format on

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "arkweb/build/features/features.h"
#include "base/functional/bind.h"
#include "base/task/single_thread_task_runner.h"
#include "base/test/task_environment.h"
#include "media/base/media_resource.h"
#include "media/base/mock_video_renderer_sink.h"
#include "media/base/native_texture_wrapper.h"
#include "media/base/pipeline_status.h"
#include "media/mojo/clients/mojo_renderer.h"
#include "media/mojo/clients/mojo_renderer_wrapper.h"
#include "media/mojo/mojom/renderer_extensions.mojom.h"
#include "media/renderers/video_overlay_factory.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/gfx/geometry/rect.h"

using ::testing::_;
using ::testing::DoAll;
using ::testing::Invoke;
using ::testing::Return;
using ::testing::SaveArgByMove;

namespace content {

class MockMPRMediaResource : public media::MediaResource {
 public:
  MockMPRMediaResource() = default;
  ~MockMPRMediaResource() override = default;

  MOCK_METHOD0(GetAllStreams, std::vector<media::DemuxerStream*>());
  MOCK_METHOD1(GetFirstStream,
               media::DemuxerStream*(media::DemuxerStream::Type type));
  MOCK_METHOD1(ForwardDurationChangeToDemuxerHost,
               void(base::TimeDelta duration));
  MOCK_METHOD1(ForwardBufferedEndTimeChangeToDemuxerHost,
               void(base::TimeDelta buffered_time));
};

class MockMPRTextureWrapper : public media::NativeTextureWrapper {
 public:
  MockMPRTextureWrapper() = default;
  ~MockMPRTextureWrapper() override = default;

  MOCK_METHOD5(
      Initialize,
      void(const base::RepeatingClosure& received_frame_cb,
           scoped_refptr<base::SingleThreadTaskRunner> compositor_task_runner,
           StreamTextureWrapperInitCB init_cb,
           media::CreateSurfaceTextureCB create_surface_cb,
           media::DestroyTextureCB destroy_surface_cb));

  MOCK_METHOD1(UpdateTextureSize, void(const gfx::Size& size));
  MOCK_METHOD0(GetCurrentFrame, scoped_refptr<media::VideoFrame>());
  MOCK_METHOD0(ClearCBOnAnyThread, void());
  MOCK_METHOD0(Destroy, void());
};

class MockMPRMojoRenderer : public media::MojoRenderer {
 public:
  MockMPRMojoRenderer(scoped_refptr<base::SequencedTaskRunner> task_runner,
                      media::VideoRendererSink* sink)
      : media::MojoRenderer(std::move(task_runner),
                            std::make_unique<media::VideoOverlayFactory>(),
                            sink,
                            mojo::NullRemote()) {}

  ~MockMPRMojoRenderer() override = default;

#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
  MOCK_METHOD5(Initialize,
               void(media::MediaResource* media_resource,
                    media::RendererClient* client,
                    media::RequestSurfaceCB request_surface_cb,
                    media::VideoDecoderChangedCB decoder_changed_cb,
                    media::PipelineStatusCallback init_cb));
#else
  MOCK_METHOD3(Initialize,
               void(media::MediaResource* media_resource,
                    media::RendererClient* client,
                    media::PipelineStatusCallback init_cb));
#endif  // BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)

#if BUILDFLAG(ARKWEB_MEDIA)
  MOCK_METHOD1(SetNativeWindowSurface, void(int native_window_id));
#endif  // BUILDFLAG(ARKWEB_MEDIA)

  MOCK_METHOD1(Flush, void(base::OnceClosure flush_cb));
  MOCK_METHOD1(StartPlayingFrom, void(base::TimeDelta time));
  MOCK_METHOD1(SetPlaybackRate, void(double playback_rate));
  MOCK_METHOD1(SetVolume, void(float volume));
  MOCK_METHOD1(SetMuted, void(bool muted));
  MOCK_METHOD0(GetMediaTime, base::TimeDelta());
};

class MockMPRRendererClient : public media::RendererClient {
 public:
  MockMPRRendererClient() = default;
  virtual ~MockMPRRendererClient() = default;

  MOCK_METHOD1(OnError, void(media::PipelineStatus status));
  MOCK_METHOD1(OnFallback, void(media::PipelineStatus status));
  MOCK_METHOD0(OnEnded, void());
  MOCK_METHOD1(OnStatisticsUpdate,
               void(const media::PipelineStatistics& stats));
  MOCK_METHOD2(OnBufferingStateChange,
               void(media::BufferingState state,
                    media::BufferingStateChangeReason reason));
  MOCK_METHOD1(OnWaiting, void(media::WaitingReason reason));
  MOCK_METHOD1(OnAudioConfigChange,
               void(const media::AudioDecoderConfig& config));
  MOCK_METHOD1(OnVideoConfigChange,
               void(const media::VideoDecoderConfig& config));
  MOCK_METHOD1(OnVideoNaturalSizeChange, void(const gfx::Size& size));
  MOCK_METHOD1(OnVideoOpacityChange, void(bool opaque));
  MOCK_METHOD0(IsVideoStreamAvailable, bool());
  MOCK_METHOD1(OnVideoFrameRateChange, void(std::optional<int> fps));
};

class OHOSMediaPlayerRendererClientTest : public ::testing::Test {
 protected:
  OHOSMediaPlayerRendererClientTest() {
    media_task_runner_ = base::SequencedTaskRunner::GetCurrentDefault();
    compositor_task_runner_ = task_environment_.GetMainThreadTaskRunner();
    mock_native_texture_wrapper_ = std::make_unique<MockMPRTextureWrapper>();
  }

  ~OHOSMediaPlayerRendererClientTest() override = default;

  void CreateClient(bool with_taint_cb) {
    mock_video_renderer_sink_ =
        std::make_unique<media::MockVideoRendererSink>();
    auto mojo_renderer = std::make_unique<MockMPRMojoRenderer>(
        media_task_runner_, mock_video_renderer_sink_.get());
    mock_mojo_renderer_ptr_ = mojo_renderer.get();

    taint_value_.reset();
    on_media_taint_changed_ = base::BindRepeating(
        [](std::optional<bool>* out, bool tainted) { *out = tainted; },
        &taint_value_);

    mojo::PendingRemote<media::mojom::MediaPlayerRendererClientExtension>
        client_extension_remote;
    auto client_extension_receiver =
        client_extension_remote.InitWithNewPipeAndPassReceiver();

    client_ = std::make_unique<OHOSMediaPlayerRendererClient>(
        std::move(client_extension_receiver), media_task_runner_,
        compositor_task_runner_, std::move(mojo_renderer),
        media::ScopedNativeTextureWrapper(mock_native_texture_wrapper_.get()),
        mock_video_renderer_sink_.get(),
        with_taint_cb ? on_media_taint_changed_
                      : base::RepeatingCallback<void(bool)>());

    media_resource_ = std::make_unique<MockMPRMediaResource>();
    renderer_client_ = std::make_unique<MockMPRRendererClient>();
  }

  void SetUp() override { CreateClient(true); }

  void TearDown() override {
    client_.reset();
    media_resource_.reset();
    renderer_client_.reset();
    task_environment_.RunUntilIdle();
  }

  void InitializeClient(media::PipelineStatusCallback init_cb = base::BindOnce(
                            [](media::PipelineStatus status) {})) {
#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
    media::RequestSurfaceCB request_surface_cb =
        base::BindOnce([](media::SurfaceCreatedCB surface_created_cb,
                          bool has_video, std::string codec_name){});
    media::VideoDecoderChangedCB decoder_changed_cb =
        base::BindRepeating([](bool changed, std::string name){});
    client_->Initialize(media_resource_.get(), renderer_client_.get(),
                        std::move(request_surface_cb),
                        std::move(decoder_changed_cb), std::move(init_cb));
#else
    client_->Initialize(media_resource_.get(), renderer_client_.get(),
                        std::move(init_cb));
#endif  // BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
    task_environment_.RunUntilIdle();
  }

  base::test::SingleThreadTaskEnvironment task_environment_;

  scoped_refptr<base::SequencedTaskRunner> media_task_runner_;
  scoped_refptr<base::SingleThreadTaskRunner> compositor_task_runner_;

  std::unique_ptr<OHOSMediaPlayerRendererClient> client_;
  std::unique_ptr<MockMPRRendererClient> renderer_client_;
  std::unique_ptr<MockMPRMediaResource> media_resource_;

  std::unique_ptr<MockMPRTextureWrapper> mock_native_texture_wrapper_;
  raw_ptr<MockMPRMojoRenderer> mock_mojo_renderer_ptr_ = nullptr;
  std::unique_ptr<media::MockVideoRendererSink> mock_video_renderer_sink_;

  base::RepeatingCallback<void(bool)> on_media_taint_changed_;
  std::optional<bool> taint_value_;
};

TEST_F(OHOSMediaPlayerRendererClientTest, Constructor_GetRendererType) {
  EXPECT_EQ(client_->GetRendererType(), media::RendererType::kOHOSMediaPlayer);
  EXPECT_EQ(client_->native_window_id_, -1);
  EXPECT_TRUE(client_->init_cb_.is_null());
}

TEST_F(OHOSMediaPlayerRendererClientTest, Destructor_CallsClearCBAndDestroy) {
  EXPECT_CALL(*mock_native_texture_wrapper_, ClearCBOnAnyThread()).Times(1);
  EXPECT_CALL(*mock_native_texture_wrapper_, Destroy()).Times(1);
  client_.reset();
}

TEST_F(OHOSMediaPlayerRendererClientTest,
       Initialize_InvokesTextureWrapperInitialize) {
  media::NativeTextureWrapper::StreamTextureWrapperInitCB saved_init_cb;
  media::CreateSurfaceTextureCB saved_create_cb;
  media::DestroyTextureCB saved_destroy_cb;

  EXPECT_CALL(*mock_native_texture_wrapper_, Initialize(_, _, _, _, _))
      .WillOnce(Invoke(
          [&](const base::RepeatingClosure&,
              const scoped_refptr<base::SingleThreadTaskRunner>&,
              media::NativeTextureWrapper::StreamTextureWrapperInitCB init_cb,
              media::CreateSurfaceTextureCB create_cb,
              media::DestroyTextureCB destroy_cb) {
            saved_init_cb = std::move(init_cb);
            saved_create_cb = std::move(create_cb);
            saved_destroy_cb = std::move(destroy_cb);
          }));

  InitializeClient();

  EXPECT_FALSE(saved_init_cb.is_null());
  EXPECT_FALSE(saved_create_cb.is_null());
  EXPECT_FALSE(saved_destroy_cb.is_null());
#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
  EXPECT_FALSE(client_->request_surface_cb_.is_null());
  EXPECT_FALSE(client_->decoder_changed_cb_.is_null());
#endif  // BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
  EXPECT_EQ(client_->media_resource_, media_resource_.get());
  EXPECT_EQ(client_->client_, renderer_client_.get());
}

TEST_F(OHOSMediaPlayerRendererClientTest,
       OnStreamTextureWrapperInitialized_Success) {
  media::NativeTextureWrapper::StreamTextureWrapperInitCB saved_init_cb;
  EXPECT_CALL(*mock_native_texture_wrapper_, Initialize(_, _, _, _, _))
      .WillOnce(SaveArgByMove<2>(&saved_init_cb));

#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
  EXPECT_CALL(
      *mock_mojo_renderer_ptr_,
      Initialize(media_resource_.get(), renderer_client_.get(), _, _, _))
      .Times(1);
#else
  EXPECT_CALL(*mock_mojo_renderer_ptr_,
              Initialize(media_resource_.get(), renderer_client_.get(), _))
      .Times(1);
#endif  // BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)

  InitializeClient();
  std::move(saved_init_cb).Run(true);
  task_environment_.RunUntilIdle();
}

TEST_F(OHOSMediaPlayerRendererClientTest,
       OnStreamTextureWrapperInitialized_Failure) {
  media::NativeTextureWrapper::StreamTextureWrapperInitCB saved_init_cb;
  media::PipelineStatus received_status = media::PIPELINE_OK;

#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
  EXPECT_CALL(*mock_mojo_renderer_ptr_, Initialize(_, _, _, _, _)).Times(0);
#else
  EXPECT_CALL(*mock_mojo_renderer_ptr_, Initialize(_, _, _)).Times(0);
#endif  // BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)

  EXPECT_CALL(*mock_native_texture_wrapper_, Initialize(_, _, _, _, _))
      .WillOnce(SaveArgByMove<2>(&saved_init_cb));

  InitializeClient(
      base::BindOnce([](media::PipelineStatus* out,
                        media::PipelineStatus status) { *out = status; },
                     &received_status));

  std::move(saved_init_cb).Run(false);
  task_environment_.RunUntilIdle();

  EXPECT_EQ(received_status,
            media::PipelineStatus::Codes::PIPELINE_ERROR_INITIALIZATION_FAILED);
}

TEST_F(OHOSMediaPlayerRendererClientTest,
       OnRemoteRendererInitialized_PipelineOK) {
  media::PipelineStatus received_status = media::PIPELINE_ERROR_ABORT;
  client_->init_cb_ =
      base::BindOnce([](media::PipelineStatus* out,
                        media::PipelineStatus status) { *out = status; },
                     &received_status);
  client_->client_ = renderer_client_.get();

  EXPECT_CALL(*renderer_client_, OnStatisticsUpdate(_))
      .WillOnce(Invoke([](const media::PipelineStatistics& stats) {
        EXPECT_TRUE(stats.video_pipeline_info.is_platform_decoder);
        EXPECT_EQ(stats.video_pipeline_info.decoder_type,
                  media::VideoDecoderType::kMediaCodec);
        EXPECT_TRUE(stats.audio_pipeline_info.is_platform_decoder);
        EXPECT_EQ(stats.audio_pipeline_info.decoder_type,
                  media::AudioDecoderType::kMediaCodec);
      }));

  client_->OnRemoteRendererInitialized(media::PIPELINE_OK);
  EXPECT_EQ(received_status, media::PIPELINE_OK);
}

TEST_F(OHOSMediaPlayerRendererClientTest,
       OnRemoteRendererInitialized_ErrorStatus) {
  media::PipelineStatus received_status = media::PIPELINE_OK;
  client_->init_cb_ =
      base::BindOnce([](media::PipelineStatus* out,
                        media::PipelineStatus status) { *out = status; },
                     &received_status);
  client_->client_ = renderer_client_.get();

  EXPECT_CALL(*renderer_client_, OnStatisticsUpdate(_)).Times(0);

  client_->OnRemoteRendererInitialized(
      media::PipelineStatus(media::PipelineStatus::Codes::PIPELINE_ERROR_READ));
  EXPECT_EQ(
      received_status,
      media::PipelineStatus(media::PipelineStatus::Codes::PIPELINE_ERROR_READ));
}

TEST_F(OHOSMediaPlayerRendererClientTest,
       OnSurfaceCreated_StoresNativeWindowId) {
  InitializeClient();
  EXPECT_NO_FATAL_FAILURE(client_->OnSurfaceCreated(5));
  EXPECT_EQ(client_->native_window_id_, 5);
  task_environment_.RunUntilIdle();
}

TEST_F(OHOSMediaPlayerRendererClientTest, OnSurfaceDestroyed_NoCrash) {
  InitializeClient();
  EXPECT_NO_FATAL_FAILURE(client_->OnSurfaceDestroyed());
}

TEST_F(OHOSMediaPlayerRendererClientTest, OnVideoSizeChange) {
  gfx::Size size(1280, 720);
  EXPECT_CALL(*mock_native_texture_wrapper_, UpdateTextureSize(size)).Times(1);
  EXPECT_CALL(*renderer_client_, OnVideoNaturalSizeChange(size)).Times(1);

  InitializeClient();
  client_->OnVideoSizeChange(size);
  task_environment_.RunUntilIdle();
}

TEST_F(OHOSMediaPlayerRendererClientTest, OnDurationChange) {
  base::TimeDelta duration = base::Seconds(60);
  EXPECT_CALL(*media_resource_, ForwardDurationChangeToDemuxerHost(duration))
      .Times(1);

  InitializeClient();
  client_->OnDurationChange(duration);
  task_environment_.RunUntilIdle();
}

TEST_F(OHOSMediaPlayerRendererClientTest, OnFrameAvailable) {
  auto mock_frame = media::VideoFrame::CreateFrame(
      media::PIXEL_FORMAT_I420, gfx::Size(640, 480), gfx::Rect(640, 480),
      gfx::Size(640, 480), base::TimeDelta());

  EXPECT_CALL(*mock_native_texture_wrapper_, GetCurrentFrame())
      .WillOnce(Return(mock_frame));

  EXPECT_CALL(*mock_video_renderer_sink_, PaintSingleFrame(_, _))
      .WillOnce(Invoke([mock_frame](scoped_refptr<media::VideoFrame> frame,
                                    bool repaint_duplicate_frame) {
        EXPECT_NE(frame.get(), mock_frame.get());
        EXPECT_EQ(frame->natural_size(), mock_frame->natural_size());
      }));

  InitializeClient();
  client_->OnFrameAvailable();
  task_environment_.RunUntilIdle();
}

TEST_F(OHOSMediaPlayerRendererClientTest, OnFrameUpdate_NoCrash) {
  InitializeClient();
  EXPECT_NO_FATAL_FAILURE(
      client_->OnFrameUpdate(media::mojom::OhosSurfaceBufferHandlePtr()));
}

TEST_F(OHOSMediaPlayerRendererClientTest, OnMediaTaintChanged_WithCallback) {
  InitializeClient();
  client_->OnMediaTaintChanged(true);
  EXPECT_EQ(taint_value_, std::optional<bool>(true));
  client_->OnMediaTaintChanged(false);
  EXPECT_EQ(taint_value_, std::optional<bool>(false));
}

TEST_F(OHOSMediaPlayerRendererClientTest, OnMediaTaintChanged_NullCallback) {
  client_.reset();
  CreateClient(false);
  EXPECT_TRUE(client_->on_media_taint_changed_.is_null());
  EXPECT_NO_FATAL_FAILURE(client_->OnMediaTaintChanged(true));
  task_environment_.RunUntilIdle();
  EXPECT_FALSE(taint_value_.has_value());
}

TEST_F(OHOSMediaPlayerRendererClientTest, OnFinishPaintCallback_NoCrash) {
  InitializeClient();
  EXPECT_NO_FATAL_FAILURE(client_->OnFinishPaintCallback());
}

TEST_F(OHOSMediaPlayerRendererClientTest, PaintNV12VideoFrame_NoCrash) {
  InitializeClient();
  EXPECT_NO_FATAL_FAILURE(
      client_->PaintNV12VideoFrame(gfx::Size(640, 480), gfx::Rect(640, 480),
                                   gfx::Size(640, 480), nullptr, 0u, -1, -1));
}

}  // namespace content
