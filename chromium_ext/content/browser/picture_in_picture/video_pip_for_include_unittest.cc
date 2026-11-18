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

#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "arkweb/build/features/features.h"
#include "arkweb/ohos_adapter_ndk/mock_ndk_api/include/mock_ndk_api.h"
#include "components/viz/common/surfaces/parent_local_surface_id_allocator.h"
#include "content/browser/media/media_web_contents_observer.h"
#include "content/public/browser/media_player_id.h"
#include "content/public/browser/video_picture_in_picture_window_controller.h"
#include "content/public/browser/web_contents_delegate.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "media/mojo/mojom/media_player.mojom.h"
#include "mojo/public/cpp/bindings/pending_associated_receiver.h"
#include "mojo/public/cpp/bindings/pending_associated_remote.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "services/media_session/public/mojom/media_session.mojom.h"
#include "third_party/blink/public/mojom/picture_in_picture/picture_in_picture.mojom.h"
// clang-format off
#define private public
#include "content/browser/picture_in_picture/video_picture_in_picture_window_controller_impl.h"
#undef private
// clang-format on
#include "content/browser/picture_in_picture/ohos_video_overlay_window.h"
#include "content/browser/picture_in_picture/picture_in_picture_session.h"
#include "content/browser/web_contents/web_contents_impl.h"
#include "content/public/test/test_renderer_host.h"
#include "testing/gtest/include/gtest/gtest.h"

#if BUILDFLAG(ARKWEB_PIP)

namespace content {

namespace {

constexpr int32_t kNoWidgetId = -1;

}  // namespace

class VideoPipForIncludeTest : public RenderViewHostTestHarness {
 protected:
  void SetUp() override {
    RenderViewHostTestHarness::SetUp();
    web_contents_impl_ = static_cast<WebContentsImpl*>(web_contents());
    controller_ =
        VideoPictureInPictureWindowControllerImpl::GetOrCreateForWebContents(
            web_contents());
    ASSERT_TRUE(controller_);
    // The tests use raw byte buffers as fake native windows. Route the NDK
    // reference/unreference calls (reached via the window adapter) to no-ops
    // so the real RefBase implementation never dereferences the fakes.
    prev_ref_ = MockNdkApi::g_mock_OH_NativeWindow_NativeObjectReference;
    prev_unref_ = MockNdkApi::g_mock_OH_NativeWindow_NativeObjectUnreference;
    MockNdkApi::g_mock_OH_NativeWindow_NativeObjectReference = [](void*) {
      return 0;
    };
    MockNdkApi::g_mock_OH_NativeWindow_NativeObjectUnreference = [](void*) {
      return 0;
    };
  }

  void TearDown() override {
    // Release any cached fake native window while the mock NDK ref/unref
    // hooks are still installed: the real adapter chain (reached at
    // WebContents destruction after the hooks are restored) would
    // dereference the fake stack-storage "window".
    if (controller_ && controller_->pip_session_widget_id_ != kNoWidgetId) {
      controller_->ReleasePipNativeWindowCacheExt();
    }
    // The session dtor expects it has been marked as stopping; Disconnect()
    // does that without touching the WebContents.
    if (controller_ && controller_->active_session_) {
      controller_->active_session_->Disconnect();
      controller_->active_session_.reset();
    }
    MockNdkApi::g_mock_OH_NativeWindow_NativeObjectReference = prev_ref_;
    MockNdkApi::g_mock_OH_NativeWindow_NativeObjectUnreference = prev_unref_;
    RenderViewHostTestHarness::TearDown();
    fake_windows_.clear();
  }

  MediaPlayerId MakePlayerId(int player_id) {
    return MediaPlayerId(web_contents()->GetPrimaryMainFrame()->GetGlobalId(),
                         player_id);
  }

  // Fake native window: 64 zeroed bytes, aligned, so the NDK ref API's
  // writes near the pointer stay in bounds. Allocated on the heap by the
  // fixture: the controller keeps the raw cache pointer beyond the test
  // body, and the teardown release path must not see dead stack memory.
  void* MakeFakeNativeWindow() {
    fake_windows_.emplace_back(new unsigned char[64]());
    return fake_windows_.back().get();
  }

  // Builds a session around real (unassociated) mojo endpoints: the session
  // ctor installs a disconnect handler on the player remote, which requires a
  // bound pipe, and Disconnect() calls into the observer remote, which also
  // must be bound. The peer receiver ends are intentionally leaked with the
  // session's lifetime: keeping the pipes open prevents disconnect
  // notifications from reaching the service_-null session, while outgoing
  // calls simply stay buffered in the pipes.
  std::unique_ptr<PictureInPictureSession> MakeSession(
      const MediaPlayerId& id) {
    mojo::PendingAssociatedRemote<media::mojom::MediaPlayer> player_remote;
    mojo::PendingAssociatedReceiver<media::mojom::MediaPlayer> player_receiver =
        player_remote.InitWithNewEndpointAndPassReceiver();
    player_receiver.EnableUnassociatedUsage();
    mojo::PendingRemote<blink::mojom::PictureInPictureSessionObserver> observer;
    mojo::PendingReceiver<blink::mojom::PictureInPictureSessionObserver>
        observer_receiver = observer.InitWithNewPipeAndPassReceiver();
    // Leaked on purpose, see the comment above.
    auto* leaked_player_receiver =
        new mojo::PendingAssociatedReceiver<media::mojom::MediaPlayer>(
            std::move(player_receiver));
    auto* leaked_observer_receiver = new mojo::PendingReceiver<
        blink::mojom::PictureInPictureSessionObserver>(
        std::move(observer_receiver));
    std::ignore = leaked_player_receiver;
    std::ignore = leaked_observer_receiver;
    mojo::PendingRemote<blink::mojom::PictureInPictureSession> session_remote;
    return std::make_unique<PictureInPictureSession>(
        nullptr /* service */, id, std::move(player_remote),
        session_remote.InitWithNewPipeAndPassReceiver(), std::move(observer));
  }

  WebContentsImpl* web_contents_impl_ = nullptr;
  VideoPictureInPictureWindowControllerImpl* controller_ = nullptr;
  std::function<int32_t(void*)> prev_ref_;
  std::function<int32_t(void*)> prev_unref_;
  std::vector<std::unique_ptr<unsigned char[]>> fake_windows_;
};

// StartSessionExt: the harness WebContents is not a WebContentsImplExt, so
// EnterPictureInPicture is never attempted and kNotSupported is returned.
TEST_F(VideoPipForIncludeTest, StartSessionExt_NoExtWebContents) {
  MediaPlayerId id = MakePlayerId(1);
  mojo::PendingAssociatedRemote<media::mojom::MediaPlayer> player_remote;
  mojo::PendingRemote<blink::mojom::PictureInPictureSessionObserver> observer;
  mojo::PendingRemote<blink::mojom::PictureInPictureSession> session_remote;
  gfx::Size window_size;

  auto result = controller_->StartSessionExt(
      nullptr /* service */, id, std::move(player_remote), viz::SurfaceId(),
      gfx::Size(320, 240), false, std::move(observer), gfx::Rect(),
      &session_remote, &window_size,
      blink::mojom::PipVideoOutputMode::kCompositorSurface);

  EXPECT_EQ(result, PictureInPictureResult::kNotSupported);
  EXPECT_EQ(controller_->pip_media_player_id_, id);
  EXPECT_EQ(controller_->pip_output_mode_ext_,
            blink::mojom::PipVideoOutputMode::kCompositorSurface);
}

TEST_F(VideoPipForIncludeTest, GetPipOutputModeExt_DefaultIsDecoderSurface) {
  EXPECT_EQ(controller_->GetPipOutputModeExt(),
            blink::mojom::PipVideoOutputMode::kDecoderSurface);
}

// SetPipOutputModeExt, same mode: the tracked player is refreshed and no
// migration happens; the probe/bind pending bits are left untouched.
TEST_F(VideoPipForIncludeTest, SetPipOutputModeExt_SameMode_RefreshesPlayer) {
  MediaPlayerId old_id = MakePlayerId(1);
  MediaPlayerId new_id = MakePlayerId(2);
  controller_->pip_media_player_id_ = old_id;
  controller_->pip_output_mode_ext_ =
      blink::mojom::PipVideoOutputMode::kCompositorSurface;

  controller_->SetPipOutputModeExt(
      new_id, blink::mojom::PipVideoOutputMode::kCompositorSurface);

  EXPECT_EQ(controller_->pip_media_player_id_, new_id);
  EXPECT_EQ(controller_->pip_output_mode_ext_,
            blink::mojom::PipVideoOutputMode::kCompositorSurface);
  EXPECT_FALSE(controller_->pip_probe_player_.has_value());
  EXPECT_FALSE(controller_->pip_decoder_bind_pending_);
}

// SetPipOutputModeExt, same mode, capability round of the probed player:
// the probe is consumed (the rebind itself early-returns: no cached window,
// no live player in the harness).
TEST_F(VideoPipForIncludeTest, SetPipOutputModeExt_ProbeCapabilityRound) {
  MediaPlayerId id = MakePlayerId(1);
  controller_->pip_output_mode_ext_ =
      blink::mojom::PipVideoOutputMode::kDecoderSurface;
  controller_->active_session_ = MakeSession(id);
  controller_->pip_probe_player_ = id;
  controller_->pip_hw_release_expected_ = true;

  controller_->SetPipOutputModeExt(
      id, blink::mojom::PipVideoOutputMode::kDecoderSurface);

  EXPECT_FALSE(controller_->pip_probe_player_.has_value());
  EXPECT_FALSE(controller_->pip_hw_release_expected_);
}

// SetPipOutputModeExt, same mode, first decoder update of another player:
// the capability probe is armed and the hw release expectation installed.
TEST_F(VideoPipForIncludeTest, SetPipOutputModeExt_ArmsProbe) {
  MediaPlayerId old_id = MakePlayerId(1);
  MediaPlayerId new_id = MakePlayerId(2);
  controller_->pip_media_player_id_ = old_id;
  controller_->pip_output_mode_ext_ =
      blink::mojom::PipVideoOutputMode::kDecoderSurface;
  controller_->active_session_ = MakeSession(old_id);

  controller_->SetPipOutputModeExt(
      new_id, blink::mojom::PipVideoOutputMode::kDecoderSurface);

  EXPECT_TRUE(controller_->pip_probe_player_.has_value());
  EXPECT_EQ(*controller_->pip_probe_player_, new_id);
  EXPECT_TRUE(controller_->pip_hw_release_expected_);
  EXPECT_FALSE(controller_->pip_hw_release_observed_);
}

// SetPipOutputModeExt, same mode with a pending compositor->decoder rebind:
// the deferred rebind executes (no cached window: safe no-op inside).
TEST_F(VideoPipForIncludeTest, SetPipOutputModeExt_DeferredRebindExecutes) {
  MediaPlayerId id = MakePlayerId(1);
  controller_->pip_output_mode_ext_ =
      blink::mojom::PipVideoOutputMode::kDecoderSurface;
  controller_->active_session_ = MakeSession(id);
  controller_->pip_decoder_bind_pending_ = true;
  controller_->pip_probe_player_ = id;
  controller_->pip_hw_release_expected_ = true;

  controller_->SetPipOutputModeExt(
      id, blink::mojom::PipVideoOutputMode::kDecoderSurface);

  EXPECT_FALSE(controller_->pip_decoder_bind_pending_);
  EXPECT_FALSE(controller_->pip_probe_player_.has_value());
  EXPECT_FALSE(controller_->pip_hw_release_expected_);
}

// SetPipOutputModeExt, mode migration with no active session: the mode is
// switched, pending probes/handovers are dropped.
TEST_F(VideoPipForIncludeTest, SetPipOutputModeExt_MigrateNoSession) {
  MediaPlayerId id = MakePlayerId(1);
  controller_->pip_output_mode_ext_ =
      blink::mojom::PipVideoOutputMode::kDecoderSurface;
  controller_->pip_probe_player_ = id;
  controller_->pip_replace_bind_pending_ = true;
  controller_->pip_replace_decoder_bind_pending_ = true;

  controller_->SetPipOutputModeExt(
      id, blink::mojom::PipVideoOutputMode::kCompositorSurface);

  EXPECT_EQ(controller_->pip_output_mode_ext_,
            blink::mojom::PipVideoOutputMode::kCompositorSurface);
  EXPECT_EQ(controller_->pip_media_player_id_, id);
  EXPECT_FALSE(controller_->pip_probe_player_.has_value());
  EXPECT_FALSE(controller_->pip_replace_bind_pending_);
  EXPECT_FALSE(controller_->pip_replace_decoder_bind_pending_);
}

// SetPipOutputModeExt, compositor->decoder migration: the surface is
// detached and the decoder rebind is deferred to the capability round.
TEST_F(VideoPipForIncludeTest, SetPipOutputModeExt_MigrateToDecoderDefers) {
  MediaPlayerId id = MakePlayerId(1);
  controller_->pip_output_mode_ext_ =
      blink::mojom::PipVideoOutputMode::kCompositorSurface;
  controller_->active_session_ = MakeSession(id);

  controller_->SetPipOutputModeExt(
      id, blink::mojom::PipVideoOutputMode::kDecoderSurface);

  EXPECT_EQ(controller_->pip_output_mode_ext_,
            blink::mojom::PipVideoOutputMode::kDecoderSurface);
  EXPECT_TRUE(controller_->pip_decoder_bind_pending_);
}

// BindPipNativeWindowExt without an active session rejects the bind and
// reports that no session owns the widget id.
TEST_F(VideoPipForIncludeTest, BindPipNativeWindowExt_NoActiveSession) {
  // Fake native window (heap-backed, see MakeFakeNativeWindow).
  void* native_window = MakeFakeNativeWindow();
  int32_t widget_id = 42;

  auto result = controller_->BindPipNativeWindowExt(native_window, &widget_id);

  EXPECT_EQ(result, PipNativeWindowBindResult::kNoActivePipSession);
  EXPECT_EQ(widget_id, kNoWidgetId);
}

// BindPipNativeWindowExt in decoder mode: the caller keeps the decoder path
// and the session widget id is issued.
TEST_F(VideoPipForIncludeTest, BindPipNativeWindowExt_DecoderMode) {
  controller_->active_session_ = MakeSession(MakePlayerId(1));
  controller_->pip_media_player_id_ = MakePlayerId(1);
  // Fake native window (heap-backed, see MakeFakeNativeWindow).
  void* native_window = MakeFakeNativeWindow();
  int32_t widget_id = kNoWidgetId;

  auto result = controller_->BindPipNativeWindowExt(native_window, &widget_id);

  EXPECT_EQ(result, PipNativeWindowBindResult::kUseExistingDecoderPath);
  EXPECT_GT(widget_id, 0);
  EXPECT_TRUE(controller_->pip_decoder_bound_player_id_.has_value());
  EXPECT_EQ(controller_->last_bound_surface_widget_id_,
            controller_->pip_session_widget_id_);
  EXPECT_EQ(widget_id, controller_->pip_session_widget_id_);
}

// BindPipNativeWindowExt in compositor mode without a window_: the
// compositor cannot be created, the bind fails.
TEST_F(VideoPipForIncludeTest, BindPipNativeWindowExt_CompositorNoWindow) {
  controller_->active_session_ = MakeSession(MakePlayerId(1));
  controller_->pip_output_mode_ext_ =
      blink::mojom::PipVideoOutputMode::kCompositorSurface;
  // Fake native window (heap-backed, see MakeFakeNativeWindow).
  void* native_window = MakeFakeNativeWindow();
  int32_t widget_id = kNoWidgetId;

  auto result = controller_->BindPipNativeWindowExt(native_window, &widget_id);

  EXPECT_EQ(result, PipNativeWindowBindResult::kBindFailed);
  EXPECT_NE(widget_id, kNoWidgetId);
}

// CachePipNativeWindowExt ignores a null window.
TEST_F(VideoPipForIncludeTest, CachePipNativeWindowExt_NullIgnored) {
  controller_->CachePipNativeWindowExt(nullptr);
  EXPECT_EQ(controller_->pip_session_widget_id_, kNoWidgetId);
  EXPECT_EQ(controller_->pip_native_window_cache_, nullptr);
}

// CachePipNativeWindowExt keeps the allocated session id when ArkUI re-fires
// with the same window, and allocates a fresh one for a different window.
TEST_F(VideoPipForIncludeTest, CachePipNativeWindowExt_ReusesSessionId) {
  // Fake native windows (heap-backed, see MakeFakeNativeWindow).
  void* window_a = MakeFakeNativeWindow();
  void* window_b = MakeFakeNativeWindow();

  controller_->CachePipNativeWindowExt(window_a);
  int32_t first_id = controller_->pip_session_widget_id_;
  EXPECT_GT(first_id, 0);

  controller_->CachePipNativeWindowExt(window_a);
  EXPECT_EQ(controller_->pip_session_widget_id_, first_id);

  controller_->CachePipNativeWindowExt(window_b);
  EXPECT_NE(controller_->pip_session_widget_id_, first_id);
}

// ReleasePipNativeWindowCacheExt drops the tracker mapping and the handle,
// and is idempotent.
TEST_F(VideoPipForIncludeTest, ReleasePipNativeWindowCacheExt_DropsMapping) {
  // Fake native window (heap-backed, see MakeFakeNativeWindow).
  void* native_window = MakeFakeNativeWindow();
  controller_->CachePipNativeWindowExt(native_window);
  ASSERT_GT(controller_->pip_session_widget_id_, 0);

  controller_->ReleasePipNativeWindowCacheExt();
  EXPECT_EQ(controller_->pip_session_widget_id_, kNoWidgetId);
  EXPECT_EQ(controller_->last_bound_surface_widget_id_, kNoWidgetId);
  EXPECT_EQ(controller_->pip_native_window_cache_, nullptr);

  controller_->ReleasePipNativeWindowCacheExt();
  EXPECT_EQ(controller_->pip_session_widget_id_, kNoWidgetId);
}

TEST_F(VideoPipForIncludeTest, IsPipSurfaceWidgetIdExt) {
  // Fake native window (heap-backed, see MakeFakeNativeWindow).
  void* native_window = MakeFakeNativeWindow();
  EXPECT_FALSE(controller_->IsPipSurfaceWidgetIdExt(0));
  EXPECT_FALSE(controller_->IsPipSurfaceWidgetIdExt(kNoWidgetId));

  controller_->CachePipNativeWindowExt(native_window);
  int32_t id = controller_->pip_session_widget_id_;
  ASSERT_GT(id, 0);
  EXPECT_TRUE(controller_->IsPipSurfaceWidgetIdExt(id));
  EXPECT_FALSE(controller_->IsPipSurfaceWidgetIdExt(id + 1));
}

// OnPictureInPictureStateChanged: an armed hw-release wait is dropped on
// exit states without binding (never bind on a closing window).
TEST_F(VideoPipForIncludeTest,
       OnPictureInPictureStateChanged_AwaitDroppedAtExit) {
  MediaPlayerId id = MakePlayerId(1);
  controller_->pip_overlay_bind_await_hw_release_ = true;
  controller_->pip_hw_release_expected_ = true;
  controller_->pip_hw_release_wait_player_ = id;

  controller_->OnPictureInPictureStateChanged(id, PIP_STATE_EXIT, 0, 0);

  EXPECT_FALSE(controller_->pip_overlay_bind_await_hw_release_);
  EXPECT_FALSE(controller_->pip_hw_release_expected_);
  EXPECT_FALSE(controller_->pip_hw_release_wait_player_.has_value());
}

// OnPictureInPictureStateChanged: exit-state variants (HLS exit, page close)
// also drop an armed wait.
TEST_F(VideoPipForIncludeTest,
       OnPictureInPictureStateChanged_AwaitDroppedAtPageClose) {
  MediaPlayerId id = MakePlayerId(1);
  controller_->pip_overlay_bind_await_hw_release_ = true;
  controller_->pip_hw_release_wait_player_ = id;

  controller_->OnPictureInPictureStateChanged(id, PIP_STATE_PAGE_CLOSE, 0, 0);

  EXPECT_FALSE(controller_->pip_overlay_bind_await_hw_release_);
  EXPECT_FALSE(controller_->pip_hw_release_wait_player_.has_value());
}

// OnPictureInPictureStateChanged: a session event for a different player
// resolves the wait (liveness fallback).
TEST_F(VideoPipForIncludeTest,
       OnPictureInPictureStateChanged_ResolvedByDifferentPlayer) {
  MediaPlayerId armed = MakePlayerId(1);
  MediaPlayerId other = MakePlayerId(2);
  controller_->pip_overlay_bind_await_hw_release_ = true;
  controller_->pip_hw_release_wait_player_ = armed;

  controller_->OnPictureInPictureStateChanged(other, PIP_STATE_PLAY, 0, 0);

  EXPECT_FALSE(controller_->pip_overlay_bind_await_hw_release_);
  EXPECT_FALSE(controller_->pip_hw_release_wait_player_.has_value());
}

// OnPictureInPictureStateChanged: same-player non-exit events keep the wait
// armed (the primary signal is the GPU hw release event).
TEST_F(VideoPipForIncludeTest,
       OnPictureInPictureStateChanged_SamePlayerKeepsWait) {
  MediaPlayerId id = MakePlayerId(1);
  controller_->pip_overlay_bind_await_hw_release_ = true;
  controller_->pip_hw_release_wait_player_ = id;

  controller_->OnPictureInPictureStateChanged(id, PIP_STATE_PLAY, 0, 0);

  EXPECT_TRUE(controller_->pip_overlay_bind_await_hw_release_);
  ASSERT_TRUE(controller_->pip_hw_release_wait_player_.has_value());
  EXPECT_EQ(*controller_->pip_hw_release_wait_player_, id);
}

// OnHwVideoGpuReleaseExt: the GPU event latches the expectation.
TEST_F(VideoPipForIncludeTest, OnHwVideoGpuReleaseExt_LatchesExpectation) {
  EXPECT_FALSE(controller_->pip_hw_release_observed_);

  controller_->pip_hw_release_expected_ = true;
  controller_->OnHwVideoGpuReleaseExt();

  EXPECT_TRUE(controller_->pip_hw_release_observed_);
}

// ResolveHwReleaseWaitExt: resolving without an armed wait keeps the latch.
TEST_F(VideoPipForIncludeTest, ResolveHwReleaseWaitExt_NotArmedKeepsLatch) {
  controller_->pip_hw_release_observed_ = true;

  controller_->ResolveHwReleaseWaitExt("test");

  EXPECT_TRUE(controller_->pip_hw_release_observed_);
  EXPECT_FALSE(controller_->pip_overlay_bind_await_hw_release_);
}

// ResolveHwReleaseWaitExt: an armed wait in decoder mode is resolved but the
// overlay bind is obsolete (mode moved on).
TEST_F(VideoPipForIncludeTest,
       ResolveHwReleaseWaitExt_ArmedDecoderModeSkipsBind) {
  controller_->pip_output_mode_ext_ =
      blink::mojom::PipVideoOutputMode::kDecoderSurface;
  controller_->pip_overlay_bind_await_hw_release_ = true;
  controller_->pip_hw_release_wait_player_ = MakePlayerId(1);

  controller_->ResolveHwReleaseWaitExt("test");

  EXPECT_FALSE(controller_->pip_overlay_bind_await_hw_release_);
  EXPECT_FALSE(controller_->pip_hw_release_wait_player_.has_value());
}

// ResolveHwReleaseWaitExt: an armed wait in compositor mode with no window
// is resolved and the deferred bind is skipped for the missing window.
TEST_F(VideoPipForIncludeTest,
       ResolveHwReleaseWaitExt_ArmedCompositorNoWindow) {
  controller_->pip_output_mode_ext_ =
      blink::mojom::PipVideoOutputMode::kCompositorSurface;
  controller_->pip_overlay_bind_await_hw_release_ = true;

  controller_->ResolveHwReleaseWaitExt("test");

  EXPECT_FALSE(controller_->pip_overlay_bind_await_hw_release_);
}

// OnPipDecoderSurfaceReleasedExt with no pending replace handover returns
// without touching state.
TEST_F(VideoPipForIncludeTest, OnPipDecoderSurfaceReleasedExt_NoPendingNoop) {
  controller_->OnPipDecoderSurfaceReleasedExt(MakePlayerId(1));
  EXPECT_FALSE(controller_->pip_replace_bind_pending_);
  EXPECT_FALSE(controller_->pip_replace_decoder_bind_pending_);
}

// OnPipDecoderSurfaceReleasedExt with an armed replace overlay bind runs the
// deferred bind (no window: safe skip) and clears the bit.
TEST_F(VideoPipForIncludeTest,
       OnPipDecoderSurfaceReleasedExt_ReplaceBindCleared) {
  controller_->pip_replace_bind_pending_ = true;

  controller_->OnPipDecoderSurfaceReleasedExt(MakePlayerId(1));

  EXPECT_FALSE(controller_->pip_replace_bind_pending_);
}

// OnPipDecoderSurfaceReleasedExt with a pending replace decoder rebind and a
// missing session skips the rebind after clearing the bit.
TEST_F(VideoPipForIncludeTest,
       OnPipDecoderSurfaceReleasedExt_ReplaceDecoderNoSession) {
  controller_->pip_replace_decoder_bind_pending_ = true;

  controller_->OnPipDecoderSurfaceReleasedExt(MakePlayerId(1));

  EXPECT_FALSE(controller_->pip_replace_decoder_bind_pending_);
}

// RunDeferredOverlayBind never binds while a close operation unwinds.
TEST_F(VideoPipForIncludeTest, RunDeferredOverlayBind_ClosingGuard) {
  controller_->is_closing_ext_ = true;
  controller_->RunDeferredOverlayBind("test");
  EXPECT_TRUE(controller_->is_closing_ext_);
}

// RunDeferredOverlayBind without a window/session skips the bind.
TEST_F(VideoPipForIncludeTest, RunDeferredOverlayBind_NoWindowSkips) {
  controller_->RunDeferredOverlayBind("test");
  EXPECT_FALSE(controller_->is_closing_ext_);
}

TEST_F(VideoPipForIncludeTest, ArmDeferredReplaceOverlayBind_SetsFlag) {
  EXPECT_FALSE(controller_->pip_replace_bind_pending_);
  controller_->ArmDeferredReplaceOverlayBind();
  EXPECT_TRUE(controller_->pip_replace_bind_pending_);
}

// DetachPipSurfaceExt clears every pending handover bit; no window owned.
TEST_F(VideoPipForIncludeTest, DetachPipSurfaceExt_ClearsPendingState) {
  controller_->pip_replace_bind_pending_ = true;
  controller_->pip_replace_decoder_bind_pending_ = true;
  controller_->pip_overlay_bind_await_hw_release_ = true;
  controller_->pip_hw_release_expected_ = true;
  controller_->pip_hw_release_observed_ = true;
  controller_->pip_probe_player_ = MakePlayerId(1);

  controller_->DetachPipSurfaceExt();

  EXPECT_FALSE(controller_->pip_replace_bind_pending_);
  EXPECT_FALSE(controller_->pip_replace_decoder_bind_pending_);
  EXPECT_FALSE(controller_->pip_overlay_bind_await_hw_release_);
  EXPECT_FALSE(controller_->pip_hw_release_expected_);
  EXPECT_FALSE(controller_->pip_hw_release_observed_);
  EXPECT_FALSE(controller_->pip_hw_release_wait_player_.has_value());
  EXPECT_FALSE(controller_->pip_probe_player_.has_value());
}

// ReassertPipContentGeometryExt without a window is a safe no-op.
TEST_F(VideoPipForIncludeTest, ReassertPipContentGeometryExt_NoWindow) {
  controller_->ReassertPipContentGeometryExt("test");
}

// CloseExt: the reentry guard keeps the pending state untouched while a
// close operation is already unwinding.
TEST_F(VideoPipForIncludeTest, CloseExt_ReentryGuardKeepsState) {
  controller_->is_closing_ext_ = true;
  controller_->pip_replace_bind_pending_ = true;

  controller_->CloseExt(false);

  EXPECT_TRUE(controller_->is_closing_ext_);
  EXPECT_TRUE(controller_->pip_replace_bind_pending_);
}

// CloseExt without a session: pending state is dropped, the cached window
// reference is released; the sessionless CloseInternal is a safe no-op.
TEST_F(VideoPipForIncludeTest, CloseExt_SessionlessClearsPendingState) {
  // Fake native window (heap-backed, see MakeFakeNativeWindow).
  void* native_window = MakeFakeNativeWindow();
  controller_->CachePipNativeWindowExt(native_window);
  controller_->pip_replace_bind_pending_ = true;
  controller_->pip_replace_decoder_bind_pending_ = true;
  controller_->pip_overlay_bind_await_hw_release_ = true;
  controller_->pip_hw_release_expected_ = true;
  controller_->pip_hw_release_observed_ = true;
  controller_->pip_probe_player_ = MakePlayerId(3);

  controller_->CloseExt(true);

  EXPECT_FALSE(controller_->is_closing_ext_);
  EXPECT_FALSE(controller_->pip_replace_bind_pending_);
  EXPECT_FALSE(controller_->pip_replace_decoder_bind_pending_);
  EXPECT_FALSE(controller_->pip_overlay_bind_await_hw_release_);
  EXPECT_FALSE(controller_->pip_hw_release_expected_);
  EXPECT_FALSE(controller_->pip_hw_release_observed_);
  EXPECT_FALSE(controller_->pip_probe_player_.has_value());
  EXPECT_EQ(controller_->pip_session_widget_id_, kNoWidgetId);
  EXPECT_EQ(controller_->pip_native_window_cache_, nullptr);
}

// CloseExt with a session: the pending state is dropped and the exit path
// runs through OnLeavingPictureInPictureExt. The session is pre-marked as
// stopping so its Shutdown() is a no-op — the harness session has no service
// and the full StopInternal chain would dereference it.
TEST_F(VideoPipForIncludeTest, CloseExt_WithSessionSafe) {
  controller_->active_session_ = MakeSession(MakePlayerId(1));
  controller_->active_session_->Disconnect();
  controller_->pip_replace_bind_pending_ = true;

  controller_->CloseExt(false);

  EXPECT_FALSE(controller_->is_closing_ext_);
  EXPECT_FALSE(controller_->pip_replace_bind_pending_);
}

// OnLeavingPictureInPictureExt with a pre-stopped session: the exit path
// clears the session without running the service-dependent StopInternal.
TEST_F(VideoPipForIncludeTest, OnLeavingPictureInPictureExt_StoppingSession) {
  controller_->active_session_ = MakeSession(MakePlayerId(1));
  controller_->active_session_->Disconnect();

  controller_->OnLeavingPictureInPictureExt(false);

  EXPECT_EQ(controller_->active_session_, nullptr);
}

// WebContentsDestroyedExt without an ext WebContents still releases the
// cached window bookkeeping.
TEST_F(VideoPipForIncludeTest, WebContentsDestroyedExt_ReleasesCache) {
  // Fake native window (heap-backed, see MakeFakeNativeWindow).
  void* native_window = MakeFakeNativeWindow();
  controller_->CachePipNativeWindowExt(native_window);
  ASSERT_GT(controller_->pip_session_widget_id_, 0);

  controller_->WebContentsDestroyedExt();

  EXPECT_EQ(controller_->pip_session_widget_id_, kNoWidgetId);
  EXPECT_EQ(controller_->pip_native_window_cache_, nullptr);
}

// GetActivePipPlayerIdExt: no media player was ever created for the
// contents, so no active pip player is reported.
TEST_F(VideoPipForIncludeTest, GetActivePipPlayerIdExt_NoPlayerAvailable) {
  auto player = controller_->GetActivePipPlayerIdExt();
  EXPECT_FALSE(player.has_value());
}

// GetActivePipPlayerIdExt returns the tracked player once it is liveness
// probed; the harness has none, so the tracked id resolves to nullopt.
TEST_F(VideoPipForIncludeTest, GetActivePipPlayerIdExt_TrackedButUnprobed) {
  controller_->pip_media_player_id_ = MakePlayerId(1);
  auto player = controller_->GetActivePipPlayerIdExt();
  EXPECT_FALSE(player.has_value());
}

// GetPipMediaPlayerIdForWindowBinding: the harness contents is not a
// WebContentsImplExt and no player is active, so no player is resolved.
TEST_F(VideoPipForIncludeTest, GetPipMediaPlayerIdForWindowBinding_NoPlayer) {
  auto player = GetPipMediaPlayerIdForWindowBinding(web_contents(), 0, 0, 0);
  EXPECT_FALSE(player.has_value());
}

// IsPipSurfaceWidgetIdForWebContents delegates to the controller of the
// contents.
TEST_F(VideoPipForIncludeTest, IsPipSurfaceWidgetIdForWebContents) {
  // Fake native window (heap-backed, see MakeFakeNativeWindow).
  void* native_window = MakeFakeNativeWindow();
  EXPECT_FALSE(IsPipSurfaceWidgetIdForWebContents(web_contents(), 0));

  controller_->CachePipNativeWindowExt(native_window);
  int32_t id = controller_->pip_session_widget_id_;
  ASSERT_GT(id, 0);
  EXPECT_TRUE(IsPipSurfaceWidgetIdForWebContents(web_contents(), id));
  EXPECT_FALSE(IsPipSurfaceWidgetIdForWebContents(web_contents(), id + 1));
}

}  // namespace content

#endif  // BUILDFLAG(ARKWEB_PIP)
