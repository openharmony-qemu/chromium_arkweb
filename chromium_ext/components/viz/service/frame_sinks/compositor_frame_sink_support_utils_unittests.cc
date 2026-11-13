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

#include <ranges>

#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "components/viz/common/quads/compositor_frame.h"
#include "components/viz/test/mock_compositor_frame_sink_client.h"
#include "ui/gfx/geometry/size.h"

#define private public
#include "arkweb/chromium_ext/components/viz/service/frame_sinks/compositor_frame_sink_support_utils.h"
#include "components/viz/service/frame_sinks/compositor_frame_sink_support.h"
#include "components/viz/service/frame_sinks/frame_sink_manager_impl.h"
#undef private

namespace viz {

class CompositorFrameSinkSupportUtilsTest : public testing::Test {
 public:
  CompositorFrameSinkSupportUtilsTest() = default;
  ~CompositorFrameSinkSupportUtilsTest() = default;

 protected:
  FrameSinkId frame_sink_id_{1, 1};
  MockCompositorFrameSinkClient compositor_frame_sink_client_;
  mojo::Remote<mojom::CompositorFrameSink> compositor_frame_sink_;
  std::unique_ptr<FrameSinkManagerImpl> manager_;
  std::unique_ptr<CompositorFrameSinkSupport> support_;

  void SetUp() override {
    manager_ = std::make_unique<FrameSinkManagerImpl>(
        FrameSinkManagerImpl::InitParams());
    support_ = std::make_unique<CompositorFrameSinkSupport>(
        /*listener=*/&compositor_frame_sink_client_, manager_.get(),
        frame_sink_id_, /*is_root=*/false);
  }

  void TearDown() override {
    support_.reset();
    manager_.reset();
  }
};

#if BUILDFLAG(ARKWEB_FLING) && BUILDFLAG(ARKWEB_SLIDE)
// Cover flingSlideMaybeSubmitCompositorFrame: scrolling start transition.
TEST_F(CompositorFrameSinkSupportUtilsTest, FlingSlide_ScrollStart) {
  CompositorFrameSinkSupportUtils utils(support_.get());
  CompositorFrame frame;
  frame.metadata.is_scrolling = true;
  ASSERT_NO_FATAL_FAILURE(utils.flingSlideMaybeSubmitCompositorFrame(frame));
}

// Cover flingSlideMaybeSubmitCompositorFrame: scrolling end after threshold.
TEST_F(CompositorFrameSinkSupportUtilsTest, FlingSlide_ScrollEnd) {
  CompositorFrameSinkSupportUtils utils(support_.get());
  // Start scrolling
  CompositorFrame start_frame;
  start_frame.metadata.is_scrolling = true;
  utils.flingSlideMaybeSubmitCompositorFrame(start_frame);
  // End scrolling with large frame_token gap to exceed g_scrolledFrameCount
  CompositorFrame end_frame;
  end_frame.metadata.is_scrolling = false;
  end_frame.metadata.frame_token = 100;
  ASSERT_NO_FATAL_FAILURE(utils.flingSlideMaybeSubmitCompositorFrame(end_frame));
}
#endif

#if BUILDFLAG(ARKWEB_MAXIMIZE_RESIZE)
// Cover maximizeResizeCompositorFrame with null surface (no-op branch).
TEST_F(CompositorFrameSinkSupportUtilsTest, MaximizeResize_NullSurface) {
  CompositorFrameSinkSupportUtils utils(support_.get());
  ASSERT_NO_FATAL_FAILURE(
      utils.maximizeResizeCompositorFrame(nullptr, gfx::Size(100, 100)));
}
#endif

#if BUILDFLAG(ARKWEB_THROTTLE_FRAME)
// Cover UpdateThrottleMode with is_root_ = false, enable = true.
TEST_F(CompositorFrameSinkSupportUtilsTest, UpdateThrottleMode_Enable) {
  CompositorFrameSinkSupportUtils utils(support_.get());
  ASSERT_NO_FATAL_FAILURE(utils.UpdateThrottleMode(true));
  EXPECT_TRUE(support_->throttle_mode_);
}

// Cover UpdateThrottleMode with is_root_ = false, enable = false,
// throttle_mode_ = false (no throttle_started_ reset).
TEST_F(CompositorFrameSinkSupportUtilsTest, UpdateThrottleMode_Disable) {
  CompositorFrameSinkSupportUtils utils(support_.get());
  ASSERT_NO_FATAL_FAILURE(utils.UpdateThrottleMode(false));
  EXPECT_FALSE(support_->throttle_mode_);
}

// Cover UpdateThrottleMode with is_root_ = false, enable = false,
// throttle_mode_ = true, throttle_started_ = true (reset path).
TEST_F(CompositorFrameSinkSupportUtilsTest, UpdateThrottleMode_DisableAfterStart) {
  CompositorFrameSinkSupportUtils utils(support_.get());
  support_->throttle_mode_ = true;
  support_->throttle_started_ = true;
  ASSERT_NO_FATAL_FAILURE(utils.UpdateThrottleMode(false));
  EXPECT_FALSE(support_->throttle_mode_);
  EXPECT_FALSE(support_->throttle_started_);
}
#endif

}  // namespace viz
