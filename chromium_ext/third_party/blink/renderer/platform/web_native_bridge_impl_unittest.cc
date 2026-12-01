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

#include "arkweb/chromium_ext/third_party/blink/renderer/platform/web_native_bridge_impl.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/run_loop.h"
#include "base/task/single_thread_task_runner.h"
#include "media/base/renderer.h"
#include "media/base/renderer_factory.h"
#include "media/base/renderer_factory_selector.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/platform/media/web_native_delegate.h"
#include "third_party/blink/public/platform/web_native_client.h"
#include "third_party/blink/public/platform/web_surface_layer_bridge.h"
#include "third_party/blink/public/platform/web_video_frame_submitter.h"
#include "third_party/blink/renderer/core/frame/frame_test_helpers.h"
#include "third_party/blink/renderer/core/frame/web_local_frame_impl.h"
#include "third_party/blink/renderer/platform/media/video_frame_compositor.h"
#include "third_party/blink/renderer/platform/testing/task_environment.h"
#include "ui/gfx/color_space.h"

namespace blink {

namespace {

using testing::NiceMock;

// Minimal media::Renderer handed out by |FakeRendererFactory|. The native
// pipeline start sequence calls the 2-argument RendererExt::Initialize()
// overload, which has a default empty implementation.
class DummyRenderer : public media::Renderer {
 public:
  DummyRenderer() = default;
  ~DummyRenderer() override = default;

  void Initialize(media::MediaResource* media_resource,
                  media::RendererClient* client,
#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
                  media::RequestSurfaceCB request_surface_cb,
                  media::VideoDecoderChangedCB decoder_changed_cb,
#endif  // BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
                  media::PipelineStatusCallback init_cb) override {
    std::move(init_cb).Run(media::PIPELINE_OK);
  }

  void SetLatencyHint(std::optional<base::TimeDelta> latency_hint) override {}
  void Flush(base::OnceClosure flush_cb) override {
    std::move(flush_cb).Run();
  }
  void StartPlayingFrom(base::TimeDelta time) override {}
  void SetPlaybackRate(double playback_rate) override {}
  void SetVolume(float volume) override {}
  base::TimeDelta GetMediaTime() override { return base::TimeDelta(); }
  media::RendererType GetRendererType() override {
    return media::RendererType::kTest;
  }
};

class FakeRendererFactory : public media::RendererFactory {
 public:
  FakeRendererFactory() = default;
  ~FakeRendererFactory() override = default;

  std::unique_ptr<media::Renderer> CreateRenderer(
      const scoped_refptr<base::SequencedTaskRunner>& media_task_runner,
      const scoped_refptr<base::TaskRunner>& worker_task_runner,
      media::AudioRendererSink* audio_renderer_sink,
      media::VideoRendererSink* video_renderer_sink,
      media::RequestOverlayInfoCB request_overlay_info_cb,
      const gfx::ColorSpace& target_color_space) override {
    ++create_renderer_count_;
    return std::make_unique<DummyRenderer>();
  }

  int create_renderer_count() const { return create_renderer_count_; }

 private:
  int create_renderer_count_ = 0;
};

// Hand-written fake instead of a gmock double because the interface has two
// overloads of CreateSurfaceLayer() and the 3-argument variant needs to return
// a value.
class FakeSurfaceLayerBridge : public WebSurfaceLayerBridge {
 public:
  FakeSurfaceLayerBridge() = default;
  ~FakeSurfaceLayerBridge() override = default;

  cc::Layer* GetCcLayer() const override { return nullptr; }
  const viz::FrameSinkId& GetFrameSinkId() const override {
    return frame_sink_id_;
  }
  const viz::SurfaceId& GetSurfaceId() const override { return surface_id_; }
  void SetContentsOpaque(bool opaque) override {
    contents_opaque_count_++;
    opaque_ = opaque;
  }
  void CreateSurfaceLayer() override { create_surface_layer_void_count_++; }
  void ClearObserver() override { clear_observer_count_++; }
  void RegisterFrameSinkHierarchy() override {}
  void UnregisterFrameSinkHierarchy() override {}

  scoped_refptr<cc::SurfaceLayer> CreateSurfaceLayer(
      cc::SurfaceLayer::RectChangeCallback callback,
      cc::SurfaceLayer::RectVisibilityChangeCallback visibilitycallback,
      cc::SurfaceLayer::LayerRemovedVisibilityCallback layerRemovedCallback)
      override {
    create_surface_layer_count_++;
    return nullptr;
  }

  void SetStretchContentToFillBounds(bool stretch) override {
    stretch_count_++;
    stretch_ = stretch;
  }

  int contents_opaque_count() const { return contents_opaque_count_; }
  int clear_observer_count() const { return clear_observer_count_; }
  int create_surface_layer_count() const { return create_surface_layer_count_; }
  int stretch_count() const { return stretch_count_; }
  bool stretch() const { return stretch_; }

 private:
  viz::FrameSinkId frame_sink_id_;
  viz::SurfaceId surface_id_;
  int contents_opaque_count_ = 0;
  int create_surface_layer_void_count_ = 0;
  int create_surface_layer_count_ = 0;
  int clear_observer_count_ = 0;
  int stretch_count_ = 0;
  bool opaque_ = false;
  bool stretch_ = false;
};

// Mirrors the mock in video_frame_compositor_unittest.cc; the compositor owns
// the submitter and forwards the EnableSubmission() sequence to it.
class MockWebVideoFrameSubmitter : public WebVideoFrameSubmitter {
 public:
  void StopUsingProvider() override {}
  MOCK_METHOD1(EnableSubmission, void(viz::SurfaceId));
  MOCK_METHOD0(StartRendering, void());
  MOCK_METHOD0(StopRendering, void());
  MOCK_CONST_METHOD0(IsDrivingFrameUpdates, bool());
  MOCK_METHOD2(Initialize, void(cc::VideoFrameProvider*, bool));
  MOCK_METHOD1(SetTransform, void(media::VideoTransformation));
  MOCK_METHOD1(SetIsSurfaceVisible, void(bool));
  MOCK_METHOD1(SetIsPageVisible, void(bool));
  MOCK_METHOD1(SetForceSubmit, void(bool));
  MOCK_METHOD1(SetForceBeginFrames, void(bool));
  MOCK_METHOD0(ResetDroppedFrameMetrics, void());
  void DidReceiveFrame() override {}
};

class MockWebNativeClient : public WebNativeClient {
 public:
  MOCK_METHOD0(Repaint, void());
  MOCK_METHOD1(SetCcLayer, void(cc::Layer*));
  MOCK_METHOD2(OnCreateNativeSurface,
               void(int, RectChangeCB));
  MOCK_METHOD1(OnLayerRectChange, void(const gfx::Rect&));
  MOCK_METHOD1(OnLayerRectVisibilityChange, void(bool));
  MOCK_METHOD1(CleanupVisibilityForRemovedLayer, void(bool));
  MOCK_METHOD0(OnDestroyNativeSurface, void());
  MOCK_METHOD1(SetStretchContentToFillBounds, void(bool));
  MOCK_METHOD0(GetStretchContentToFillBounds, bool());
};

class FakeWebNativeDelegate : public WebNativeDelegate {
 public:
  FakeWebNativeDelegate() = default;
  ~FakeWebNativeDelegate() override = default;

  bool IsFrameHidden() override { return false; }
  int AddObserver(WebNativeDelegate::Observer* observer) override {
    observer_count_++;
    return observer_count_;
  }
  void RemoveObserver(int player_id) override { removed_ids_.push_back(player_id); }

  base::WeakPtr<WebNativeDelegate> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }

  int observer_count() const { return observer_count_; }
  const std::vector<int>& removed_ids() const { return removed_ids_; }

 private:
  int observer_count_ = 0;
  std::vector<int> removed_ids_;
  base::WeakPtrFactory<FakeWebNativeDelegate> weak_factory_{this};
};

}  // namespace

class WebNativeBridgeImplTest : public testing::Test {
 public:
  WebNativeBridgeImplTest() = default;
  WebNativeBridgeImplTest(const WebNativeBridgeImplTest&) = delete;
  WebNativeBridgeImplTest& operator=(const WebNativeBridgeImplTest&) = delete;
  ~WebNativeBridgeImplTest() override = default;

  void SetUp() override {
    web_view_helper_.Initialize();
    auto task_runner = base::SingleThreadTaskRunner::GetCurrentDefault();

    auto factory = std::make_unique<FakeRendererFactory>();
    factory_ = factory.get();
    renderer_factory_selector_ =
        std::make_unique<media::RendererFactorySelector>();
    renderer_factory_selector_->AddFactory(media::RendererType::kTest,
                                           std::move(factory));
    renderer_factory_selector_->SetBaseRendererType(media::RendererType::kTest);

    auto submitter = std::make_unique<NiceMock<MockWebVideoFrameSubmitter>>();
    compositor_ = std::make_unique<VideoFrameCompositor>(
        task_runner, std::move(submitter));

    create_bridge_callback_ = base::BindOnce(
        [](WebSurfaceLayerBridgeObserver*, cc::UpdateSubmissionStateCB)
            -> std::unique_ptr<WebSurfaceLayerBridge> {
          return std::make_unique<FakeSurfaceLayerBridge>();
        });
  }

  void TearDown() override {
    // Make sure every pending task (including the pipeline teardown trampolined
    // through the DestructionHelper) has run before the WebViewHelper and the
    // task environment go away.
    base::RunLoop().RunUntilIdle();
    web_view_helper_.Reset();
  }

  // Variant with an explicit delegate weak pointer, so a test can destroy the
  // delegate before the bridge and exercise the dangling-weak-ptr dtor path.
  std::unique_ptr<WebNativeBridgeImpl> CreateBridgeWithDelegate(
      base::WeakPtr<WebNativeDelegate> delegate) {
    return std::make_unique<WebNativeBridgeImpl>(
        web_view_helper_.LocalMainFrame(), &client_, std::move(delegate),
        std::move(renderer_factory_selector_), std::move(compositor_),
        base::SingleThreadTaskRunner::GetCurrentDefault(),
        base::SingleThreadTaskRunner::GetCurrentDefault(),
        std::move(create_bridge_callback_));
  }

 protected:
  std::unique_ptr<WebNativeBridgeImpl> CreateBridge() {
    return std::make_unique<WebNativeBridgeImpl>(
        web_view_helper_.LocalMainFrame(), &client_,
        delegate_.GetWeakPtr(),
        std::move(renderer_factory_selector_), std::move(compositor_),
        base::SingleThreadTaskRunner::GetCurrentDefault(),
        base::SingleThreadTaskRunner::GetCurrentDefault(),
        std::move(create_bridge_callback_));
  }

  test::TaskEnvironment task_environment_;
  frame_test_helpers::WebViewHelper web_view_helper_;
  MockWebNativeClient client_;
  FakeWebNativeDelegate delegate_;
  raw_ptr<FakeRendererFactory> factory_ = nullptr;
  std::unique_ptr<media::RendererFactorySelector> renderer_factory_selector_;
  std::unique_ptr<VideoFrameCompositor> compositor_;
  CreateSurfaceLayerBridgeCB create_bridge_callback_;
};

// Coverage-instrumented builds normally flush the LLVM counters from an
// atexit handler in the profile runtime, but the test process exit path does
// not run it. A global test environment dumps the whole accumulated counter
// state once every test has finished, regardless of the order in which the
// suites run. The weak symbol is null in non-instrumented builds, making
// this a no-op.
extern "C" __attribute__((weak)) int __llvm_profile_write_file(void);
namespace {
class CoverageFlushEnvironment : public testing::Environment {
 public:
  void TearDown() override {
    if (__llvm_profile_write_file) {
      __llvm_profile_write_file();
    }
  }
};

// Static initialization runs before main(), so the environment is
// registered before RUN_ALL_TESTS() and TearDown() runs after every test.
const bool kCoverageFlushRegistered = [] {
  testing::AddGlobalTestEnvironment(new CoverageFlushEnvironment);
  return true;
}();
}  // namespace

TEST_F(WebNativeBridgeImplTest, ConstructionRegistersWithDelegate) {
  auto bridge = CreateBridge();
  EXPECT_EQ(delegate_.observer_count(), 1);
  EXPECT_EQ(bridge->GetDelegateId(), 1);
}

TEST_F(WebNativeBridgeImplTest, SimpleClientForwarding) {
  auto bridge = CreateBridge();

  const gfx::Rect kRect(1, 2, 3, 4);
  EXPECT_CALL(client_, OnLayerRectChange(kRect));
  bridge->OnLayerRectChange(kRect);
  EXPECT_EQ(bridge->NaturalSize(), kRect.size());

  EXPECT_CALL(client_, OnLayerRectVisibilityChange(true));
  bridge->OnLayerRectVisibilityChange(true);
  EXPECT_CALL(client_, CleanupVisibilityForRemovedLayer(false));
  bridge->CleanupVisibilityForRemovedLayer(false);

  EXPECT_CALL(client_, Repaint());
  bridge->OnFirstFrame(base::TimeTicks(), true);

  EXPECT_CALL(client_, OnCreateNativeSurface(7, testing::_));
  bridge->OnSurfaceCreated(media::RectChangedCB(), 7);

  EXPECT_CALL(client_, OnDestroyNativeSurface());
  bridge->OnSurfaceDestroyed();

  // No-op overrides.
  bridge->OnWebLayerUpdated();
  bridge->OnSurfaceIdUpdated(viz::SurfaceId());

  // Without a bridge these only touch |compositor_|.
  bridge->SetStretchContentToFillBounds(true);
  bridge->UpdateDeviceScaleFactor(2.0f);
}

TEST_F(WebNativeBridgeImplTest, StartPipelineActivatesSurfaceLayer) {
  // The pipeline reports metadata (SetLayer) and then creates a renderer via
  // the factory selector. SetCcLayer fires during pipeline activation (with
  // the fake surface-layer bridge's null layer) and again at teardown with
  // nullptr, so allow any number of calls.
  EXPECT_CALL(client_, OnLayerRectChange(testing::_)).Times(testing::AnyNumber());
  EXPECT_CALL(client_, GetStretchContentToFillBounds())
      .Times(testing::AnyNumber())
      .WillRepeatedly(testing::Return(false));
  EXPECT_CALL(client_, SetCcLayer(testing::_)).Times(testing::AnyNumber());

  auto bridge = CreateBridge();
  bridge->StartPipeline();
  base::RunLoop().RunUntilIdle();

  EXPECT_GE(factory_->create_renderer_count(), 1);

  // Stretch updates are forwarded to the surface-layer bridge, not the
  // client; the call here merely exercises the forwarding branch.
  bridge->SetStretchContentToFillBounds(true);
  bridge->RegisterContentsLayer(nullptr);
  bridge->UnregisterContentsLayer(nullptr);

  bridge.reset();
  base::RunLoop().RunUntilIdle();
}

// NOTE: the |client_|-null branches (OnFirstFrame / ActivateSurfaceLayer-
// ForSameLayer) are unreachable in practice: the ctor DCHECKs |client_| and
// StartPipeline dereferences it unconditionally (TargetColorSpace()), so
// |client_| is never null after construction. They are documented as
// unreachable for the coverage report instead of being tested.

// Covers ~WebNativeBridgeImpl's dangling-delegate branch: |delegate_| is a
// WeakPtr, so destroying the delegate before the bridge makes the dtor's
// |if (delegate_)| take the false path (no RemoveObserver call).
TEST_F(WebNativeBridgeImplTest, DestructorWithDeadDelegate) {
  auto delegate = std::make_unique<FakeWebNativeDelegate>();
  auto bridge = CreateBridgeWithDelegate(delegate->GetWeakPtr());
  EXPECT_EQ(delegate->observer_count(), 1);

  delegate.reset();
  bridge.reset();
  base::RunLoop().RunUntilIdle();
}

// Covers OnSetLayer's already-activated fast path: after StartPipeline has
// activated the same-layer surface once, a second OnSetLayer() must skip
// ActivateSurfaceLayerForSameLayer().
TEST_F(WebNativeBridgeImplTest, OnSetLayerAfterActivationIsNoop) {
  EXPECT_CALL(client_, OnLayerRectChange(testing::_)).Times(testing::AnyNumber());
  EXPECT_CALL(client_, GetStretchContentToFillBounds())
      .Times(testing::AnyNumber())
      .WillRepeatedly(testing::Return(false));
  EXPECT_CALL(client_, SetCcLayer(testing::_)).Times(testing::AnyNumber());

  auto bridge = CreateBridge();
  bridge->StartPipeline();
  base::RunLoop().RunUntilIdle();

  // Second OnSetLayer: |surface_layer_for_same_layer_| is already true.
  bridge->OnSetLayer();

  bridge.reset();
  base::RunLoop().RunUntilIdle();
}

TEST_F(WebNativeBridgeImplTest, StartWithExplicitRendererType) {
  auto bridge = CreateBridge();
  auto renderer = bridge->CreateRenderer(media::RendererType::kTest);
  EXPECT_NE(renderer, nullptr);
  EXPECT_EQ(factory_->create_renderer_count(), 1);

  bridge.reset();
  base::RunLoop().RunUntilIdle();
    if (__llvm_profile_write_file) {
      __llvm_profile_write_file();
    }
}

// The LLVM coverage counters are flushed from a global test environment's
// TearDown() (declared near the top of this file), which runs after every
// test has finished instead of relying on test ordering.

}  // namespace blink
