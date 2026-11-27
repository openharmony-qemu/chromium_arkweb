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

#if BUILDFLAG(ARKWEB_MEDIA)
TEST_F(MojoRendererTest, SetNativeWindowSurface) {
  ASSERT_NO_FATAL_FAILURE(mojo_renderer_->SetNativeWindowSurface(456));
  Destroy();
}
#endif

#if BUILDFLAG(ARKWEB_CUSTOM_VIDEO_PLAYER)
TEST_F(MojoRendererTest, SetMuted) {
  bool muted = true;
  mojo_renderer_->SetMuted(muted);
  EXPECT_EQ(muted, mojo_renderer_->muted_);
  Destroy();
}

TEST_F(MojoRendererTest, SetSurfaceId) {
  const gfx::Rect test_rect(10, 20, 30, 40);
  ASSERT_NO_FATAL_FAILURE(mojo_renderer_->SetSurfaceId(5, test_rect));
  Destroy();
}

TEST_F(MojoRendererTest, SetMediaSourceList) {
  std::vector<media::Renderer::MediaSourceInfo> source_infos;
  media::Renderer::MediaSourceInfo info;
  info.media_format = "video/mp4";
  info.media_source = "http://proxy1.com";
  source_infos.emplace_back(std::move(info));
  mojo_renderer_->SetMediaSourceList(source_infos);
  EXPECT_FALSE(mojo_renderer_->source_infos_.empty());
  Destroy();
}

TEST_F(MojoRendererTest, SetMediaControls) {
  std::vector<std::string> controls_list;
  bool show_media_controls = true;
  mojo_renderer_->SetMediaControls(show_media_controls, controls_list);
  EXPECT_TRUE(show_media_controls == mojo_renderer_->show_media_controls_);
  Destroy();
}

TEST_F(MojoRendererTest, SetPoster) {
  std::string url = "http://proxy1.com";
  mojo_renderer_->SetPoster(url);
  EXPECT_EQ(mojo_renderer_->poster_url_, url);
  Destroy();
}

TEST_F(MojoRendererTest, SetAttributes) {
  base::flat_map<std::string, std::string> attributes;
  attributes["preload"] = "metadata";
  mojo_renderer_->SetAttributes(attributes);
  EXPECT_FALSE(mojo_renderer_->attributes_.empty());
  Destroy();
}

TEST_F(MojoRendererTest, SetReferrer) {
  std::string referrer = "https://example.com/video.html";
  mojo_renderer_->SetReferrer(referrer);
  EXPECT_EQ(mojo_renderer_->referrer_, referrer);
  Destroy();
}

TEST_F(MojoRendererTest, IsAudio) {
  mojo_renderer_->SetIsAudio(true);
  EXPECT_TRUE(mojo_renderer_->IsAudio());
  Destroy();
}

TEST_F(MojoRendererTest, SetMediaPlayerState) {
  EXPECT_CALL(*mock_renderer_, SetMediaPlayerState(true, 1));
  ASSERT_NO_FATAL_FAILURE(mojo_renderer_->SetMediaPlayerState(true, 1));
  base::RunLoop().RunUntilIdle();
  Destroy();
}
#endif

#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
TEST_F(MojoRendererTest, SetPreciseSeekTarget) {
  ASSERT_NO_FATAL_FAILURE(mojo_renderer_->SetPreciseSeekTarget(123));
  Destroy();
}
#endif

#if BUILDFLAG(ARKWEB_PIP)
TEST_F(MojoRendererTest, PipEnable) {
  ASSERT_NO_FATAL_FAILURE(mojo_renderer_->PipEnable(true));
  Destroy();
}
#endif

#if BUILDFLAG(ARKWEB_MEDIA_DMABUF)
TEST_F(MojoRendererTest, RecycleDmaBuffer) {
  ASSERT_NO_FATAL_FAILURE(mojo_renderer_->RecycleDmaBuffer());
  Destroy();
}

TEST_F(MojoRendererTest, ResumeDmaBuffer) {
  ASSERT_NO_FATAL_FAILURE(mojo_renderer_->ResumeDmaBuffer());
  Destroy();
}
#endif

#if BUILDFLAG(ARKWEB_CUSTOM_VIDEO_PLAYER)
TEST_F(MojoRendererTest, SetMediaSourceList_EmptyList) {
  mojo_renderer_->source_infos_.resize(2);
  ASSERT_EQ(mojo_renderer_->source_infos_.size(), 2u);
  mojo_renderer_->SetMediaSourceList({});
  EXPECT_TRUE(mojo_renderer_->source_infos_.empty());
  Destroy();
}

TEST_F(MojoRendererTest, SetMediaSourceList_MultipleSources) {
  std::vector<media::Renderer::MediaSourceInfo> source_infos;
  media::Renderer::MediaSourceInfo info1;
  info1.media_source = "http://source1.com";
  info1.media_format = "video/mp4";
  source_infos.emplace_back(std::move(info1));
  media::Renderer::MediaSourceInfo info2;
  info2.media_source = "http://source2.com";
  info2.media_format = "application/vnd.apple.mpegurl";
  source_infos.emplace_back(std::move(info2));
  mojo_renderer_->SetMediaSourceList(source_infos);
  ASSERT_EQ(mojo_renderer_->source_infos_.size(), 2u);
  EXPECT_EQ(mojo_renderer_->source_infos_[0]->media_source,
            "http://source1.com");
  EXPECT_EQ(mojo_renderer_->source_infos_[0]->media_format, "video/mp4");
  EXPECT_EQ(mojo_renderer_->source_infos_[1]->media_source,
            "http://source2.com");
  EXPECT_EQ(mojo_renderer_->source_infos_[1]->media_format,
            "application/vnd.apple.mpegurl");
  Destroy();
}

TEST_F(MojoRendererTest, SetMediaControls_HideWithControls) {
  mojo_renderer_->show_media_controls_ = true;
  std::vector<std::string> controls_list = {"play", "pause", "fullscreen"};
  mojo_renderer_->SetMediaControls(false, controls_list);
  EXPECT_FALSE(mojo_renderer_->show_media_controls_);
  ASSERT_EQ(mojo_renderer_->controls_list_.size(), 3u);
  EXPECT_EQ(mojo_renderer_->controls_list_[1], "pause");
  Destroy();
}

TEST_F(MojoRendererTest, SetMuted_ToggleOff) {
  mojo_renderer_->muted_ = true;
  mojo_renderer_->SetMuted(false);
  EXPECT_FALSE(mojo_renderer_->muted_);
  Destroy();
}

TEST_F(MojoRendererTest, IsAudio_DefaultFalse) {
  EXPECT_FALSE(mojo_renderer_->IsAudio());
  mojo_renderer_->SetIsAudio(false);
  EXPECT_FALSE(mojo_renderer_->IsAudio());
  Destroy();
}

TEST_F(MojoRendererTest, SetAttributes_ReplacesPrevious) {
  mojo_renderer_->attributes_ = {{"stale", "value"}};
  base::flat_map<std::string, std::string> attributes;
  attributes["preload"] = "auto";
  attributes["x5-playsinline"] = "true";
  mojo_renderer_->SetAttributes(attributes);
  ASSERT_EQ(mojo_renderer_->attributes_.size(), 2u);
  EXPECT_EQ(mojo_renderer_->attributes_.at("preload"), "auto");
  EXPECT_EQ(mojo_renderer_->attributes_.count("stale"), 0u);
  Destroy();
}
#endif  // ARKWEB_CUSTOM_VIDEO_PLAYER

#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
template <typename T>
auto ArkWebHasSurfaceDoneCallback(int)
    -> decltype(std::declval<T&>().OnRequestVideoSurfaceDone(
                    0, base::OnceClosure()),
                char());

template <typename T>
long ArkWebHasSurfaceDoneCallback(...);

template <typename T>
void ArkWebCallOnRequestVideoSurfaceDone(T* renderer,
                                         int32_t widget_id,
                                         base::OnceClosure done_cb) {
  if constexpr (sizeof(ArkWebHasSurfaceDoneCallback<T>(0)) == sizeof(char)) {
    renderer->OnRequestVideoSurfaceDone(widget_id, std::move(done_cb));
  } else {
    renderer->OnRequestVideoSurfaceDone(widget_id);
  }
}

TEST_F(MojoRendererTest, OnRequestVideoSurfaceDone_Unbound_RunsDoneCb) {
  bool done_called = false;
  auto done_cb = base::BindOnce([](bool* flag) { *flag = true; },
                                base::Unretained(&done_called));
  ASSERT_NO_FATAL_FAILURE(ArkWebCallOnRequestVideoSurfaceDone(
      mojo_renderer_.get(), 789, std::move(done_cb)));
  if constexpr (sizeof(ArkWebHasSurfaceDoneCallback<MojoRenderer>(0)) ==
                sizeof(char)) {
    EXPECT_TRUE(done_called);
  }
  Destroy();
}

TEST_F(MojoRendererTest, OnRequestVideoSurfaceDone_Unbound_NullDoneCb) {
  ASSERT_NO_FATAL_FAILURE(ArkWebCallOnRequestVideoSurfaceDone(
      mojo_renderer_.get(), 790, base::OnceClosure()));
  Destroy();
}
#endif  // ARKWEB_VIDEO_ASSISTANT
