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
#include "content/renderer/media/ohos/native_renderer_client.h"
#undef private
// clang-format on

#include <memory>
#include <optional>
#include <utility>

#include "arkweb/build/features/features.h"
#include "base/functional/bind.h"
#include "base/task/single_thread_task_runner.h"
#include "base/test/task_environment.h"
#include "media/base/mock_video_renderer_sink.h"
#include "media/base/native_texture_wrapper.h"
#include "media/base/pipeline_status.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/gfx/geometry/rect.h"

using ::testing::_;
using ::testing::Invoke;
using ::testing::Return;

namespace content {

class MockNativeRCTextureWrapper : public media::NativeTextureWrapper {
 public:
  MockNativeRCTextureWrapper() = default;
  ~MockNativeRCTextureWrapper() override = default;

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

class NativeRenderClientTest : public ::testing::Test {
 protected:
  NativeRenderClientTest() {
    media_task_runner_ = base::SequencedTaskRunner::GetCurrentDefault();
    compositor_task_runner_ = task_environment_.GetMainThreadTaskRunner();
    mock_native_texture_wrapper_ =
        std::make_unique<MockNativeRCTextureWrapper>();
    mock_video_renderer_sink_ =
        std::make_unique<media::MockVideoRendererSink>();
    client_ = std::make_unique<NativeRenderClient>(
        media_task_runner_, compositor_task_runner_,
        media::ScopedNativeTextureWrapper(mock_native_texture_wrapper_.get()),
        mock_video_renderer_sink_.get());
  }

  ~NativeRenderClientTest() override {
    // Destroy |client_| before the member mocks are destroyed: members are
    // destroyed in reverse declaration order, so |mock_native_texture_wrapper_|
    // would otherwise be dead when ~NativeRenderClient calls
    // ClearCBOnAnyThread()/Destroy() on it.
    client_.reset();
  }

  base::test::SingleThreadTaskEnvironment task_environment_;

  scoped_refptr<base::SequencedTaskRunner> media_task_runner_;
  scoped_refptr<base::SingleThreadTaskRunner> compositor_task_runner_;

  std::unique_ptr<NativeRenderClient> client_;
  std::unique_ptr<MockNativeRCTextureWrapper> mock_native_texture_wrapper_;
  std::unique_ptr<media::MockVideoRendererSink> mock_video_renderer_sink_;
};

TEST_F(NativeRenderClientTest, Constructor_AndRendererType) {
  EXPECT_EQ(client_->GetRendererType(), media::RendererType::kNative);
  EXPECT_TRUE(client_->create_texture_cb_.is_null());
  EXPECT_TRUE(client_->destroy_texture_cb_.is_null());
  EXPECT_EQ(client_->sink_, mock_video_renderer_sink_.get());
}

TEST_F(NativeRenderClientTest, Destructor_CallsClearCBAndDestroy) {
  EXPECT_CALL(*mock_native_texture_wrapper_, ClearCBOnAnyThread()).Times(1);
  EXPECT_CALL(*mock_native_texture_wrapper_, Destroy()).Times(1);
  client_.reset();
}

TEST_F(NativeRenderClientTest, Initialize_StoresCallbacks) {
  EXPECT_CALL(*mock_native_texture_wrapper_, Initialize(_, _, _, _, _))
      .Times(1);

  media::CreateTextureCB create_texture_cb =
      base::BindOnce([](media::RectChangedCB rect_changed_cb, int id) {});
  media::DestroyTextureCB destroy_texture_cb = base::BindOnce([]() {});

  client_->Initialize(std::move(create_texture_cb),
                      std::move(destroy_texture_cb));
  task_environment_.RunUntilIdle();

  EXPECT_FALSE(client_->create_texture_cb_.is_null());
  EXPECT_FALSE(client_->destroy_texture_cb_.is_null());
}

TEST_F(NativeRenderClientTest, OnSurfaceCreated_RunsCreateTextureCb) {
  media::RectChangedCB received_rect_changed_cb;
  std::optional<int> received_id;
  media::CreateTextureCB create_texture_cb = base::BindOnce(
      [](media::RectChangedCB* out_cb, std::optional<int>* out_id,
         media::RectChangedCB rect_changed_cb, int native_embed_id) {
        *out_cb = std::move(rect_changed_cb);
        *out_id = native_embed_id;
      },
      &received_rect_changed_cb, &received_id);

  EXPECT_CALL(*mock_native_texture_wrapper_, Initialize(_, _, _, _, _))
      .Times(1);
  client_->Initialize(std::move(create_texture_cb), base::BindOnce([]() {}));

  client_->OnSurfaceCreated(9);
  EXPECT_EQ(received_id, std::optional<int>(9));
  EXPECT_FALSE(received_rect_changed_cb.is_null());

  gfx::Rect rect(0, 0, 320, 240);
  EXPECT_CALL(*mock_native_texture_wrapper_, UpdateTextureSize(rect.size()))
      .Times(1);
  received_rect_changed_cb.Run(rect);
  task_environment_.RunUntilIdle();
}

TEST_F(NativeRenderClientTest, OnSurfaceDestroy_WithCallback) {
  bool destroy_called = false;
  EXPECT_CALL(*mock_native_texture_wrapper_, Initialize(_, _, _, _, _))
      .Times(1);
  client_->Initialize(
      base::BindOnce([](media::RectChangedCB rect_changed_cb, int id) {}),
      base::BindOnce([](bool* flag) { *flag = true; }, &destroy_called));

  client_->OnSurfaceDestroy();
  EXPECT_TRUE(destroy_called);
  EXPECT_TRUE(client_->destroy_texture_cb_.is_null());
}

TEST_F(NativeRenderClientTest, OnSurfaceDestroy_NullCallback) {
  EXPECT_TRUE(client_->destroy_texture_cb_.is_null());
  EXPECT_NO_FATAL_FAILURE(client_->OnSurfaceDestroy());
}

TEST_F(NativeRenderClientTest, OnFrameAvailable_ValidFrame) {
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

  client_->OnFrameAvailable();
  task_environment_.RunUntilIdle();
}

TEST_F(NativeRenderClientTest, OnFrameAvailable_NullFrame) {
  EXPECT_CALL(*mock_native_texture_wrapper_, GetCurrentFrame())
      .WillOnce(Return(nullptr));
  EXPECT_CALL(*mock_video_renderer_sink_, PaintSingleFrame(_, _)).Times(0);

  EXPECT_NO_FATAL_FAILURE(client_->OnFrameAvailable());
  task_environment_.RunUntilIdle();
}

TEST_F(NativeRenderClientTest, OnSizeChange) {
  gfx::Rect rect(0, 0, 1280, 720);
  EXPECT_CALL(*mock_native_texture_wrapper_, UpdateTextureSize(rect.size()))
      .Times(1);
  client_->OnSizeChange(rect);
}

}  // namespace content
