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
#ifndef CONTENT_BROWSER_PICTURE_IN_PICTURE_VIDEO_PICTURE_IN_PICTURE_WINDOW_CONTROLLER_IMPL_H_
#error \
    "This file must be included from video_picture_in_picture_window_controller_impl.cc"
#endif
#include "base/functional/callback_helpers.h"
#include "base/time/time.h"
#include "arkweb/chromium_ext/components/viz/host/hw_video_release_observer.h"
#include "arkweb/chromium_ext/content/browser/picture_in_picture/ohos_video_overlay_window.h"
#include "arkweb/chromium_ext/gpu/ipc/common/nweb_native_window_tracker.h"
#include "content/browser/media/media_web_contents_observer.h"
namespace content {

#if BUILDFLAG(ARKWEB_PIP)
namespace {

// The id sent to the ArkUI PIP layer as the pip-controller identity. It must
// be stable across player changes (src switches) so that WebPattern::CreatePip
// reuses the running pip controller instead of recreating the pip window
// (recreation closes the old window, which races the new one and drops
// system-side EXIT events). The video element's frame child id is stable for
// the lifetime of the PIP session; the current player is tracked separately.
int StablePipDelegateId(int frame_child_id) {
  return frame_child_id;
}

// Safe liveness probe for a media player: GetMediaPlayerRemote() looks the
// id up with map::at(), which terminates the process on a miss (exceptions
// are disabled), so ids that may be stale (player destroyed by a src switch
// or during web contents teardown) must be probed through the map scan
// instead.
bool IsPipPlayerAvailable(MediaWebContentsObserver* observer,
                          const MediaPlayerId& id) {
  if (!observer) {
    return false;
  }
  bool status = false;
  observer->GetMediaPlayerId(id.player_id, id.frame_routing_id.child_id,
                             id.frame_routing_id.frame_routing_id, status);
  return status;
}

// Process-wide fan-out for the GPU hw video release event. The event has no
// decoder identity, so all pip controllers are notified; only armed ones act.
void FanOutHwVideoGpuRelease() {
  for (WebContentsImpl* contents : WebContentsImpl::GetAllWebContents()) {
    // Read-only lookup: never create controllers for WebContents that never
    // entered PIP.
    VideoPictureInPictureWindowControllerImpl* controller =
        VideoPictureInPictureWindowControllerImpl::FromWebContents(contents);
    if (controller) {
      controller->OnHwVideoGpuReleaseExt();
    }
  }
}

// Installs the fan-out as the process-wide hw-video-release subscriber
// (idempotent, zero cost).
void EnsureHwVideoReleaseSubscription() {
  static const bool subscribed = [] {
    viz::HwVideoReleaseObserverRegistry::Get()->SetSubscriber(
        base::BindRepeating(&FanOutHwVideoGpuRelease));
    return true;
  }();
  DCHECK(subscribed);
}

}  // namespace

void VideoPictureInPictureWindowControllerImpl::CloseExt(
    bool should_pause_video) {
  LOG(INFO) << "[ArkWeb PIP] CloseExt should_pause=" << should_pause_video;
  if (is_closing_ext_) {
    return;
  }

  is_closing_ext_ = true;
  pip_replace_bind_pending_ = false;
  pip_replace_decoder_bind_pending_ = false;
  pip_overlay_bind_await_hw_release_ = false;
  pip_hw_release_expected_ = false;
  pip_hw_release_observed_ = false;
  pip_hw_release_wait_player_.reset();
  pip_probe_player_.reset();
  if (window_) {
    window_->Close();
  }
  ReleasePipNativeWindowCacheExt();
  CloseInternal(should_pause_video);
  is_closing_ext_ = false;
}

PictureInPictureResult
VideoPictureInPictureWindowControllerImpl::StartSessionExt(
    PictureInPictureServiceImpl* service,
    const MediaPlayerId& player_id,
    mojo::PendingAssociatedRemote<media::mojom::MediaPlayer> player_remote,
    const viz::SurfaceId& surface_id,
    const gfx::Size& natural_size,
    bool show_play_pause_button,
    mojo::PendingRemote<blink::mojom::PictureInPictureSessionObserver> observer,
    const gfx::Rect& source_bounds,
    mojo::PendingRemote<blink::mojom::PictureInPictureSession>* session_remote,
    gfx::Size* window_size,
    blink::mojom::PipVideoOutputMode output_mode) {
  // Install the GPU hw release subscription up front (idempotent, zero cost).
  EnsureHwVideoReleaseSubscription();
  pip_media_player_id_ = player_id;
  pip_output_mode_ext_ = output_mode;
  PictureInPictureResult result = PictureInPictureResult::kNotSupported;
  if (!GetWebContentsImpl() || !GetWebContentsImpl()->AsWebContentsImplExt()) {
    LOG(ERROR) << "[ArkWeb PIP] GetWebContentsImpl is null.";
    return result;
  }
  result = GetWebContentsImpl()->EnterPictureInPicture();
  LOG(INFO) << "[ArkWeb PIP] enter:" << __func__
            << " result:" << static_cast<int>(result)
            << " size:" << natural_size.ToString()
            << " bounds:" << source_bounds.ToString()
            << " mode:" << static_cast<int>(pip_output_mode_ext_) << " "
            << player_id.player_id << " " << player_id.frame_routing_id.child_id
            << " " << player_id.frame_routing_id.frame_routing_id;
  GetWebContentsImpl()->AsWebContentsImplExt()->OnPip(
      PIP_STATE_ENTER, StablePipDelegateId(player_id.frame_routing_id.child_id),
      player_id.frame_routing_id.child_id,
      player_id.frame_routing_id.frame_routing_id, natural_size.width(),
      natural_size.height());

  // Picture-in-Picture may not be supported by all embedders, so we should only
  // create the session if the EnterPictureInPicture request was successful.
  if (result != PictureInPictureResult::kSuccess) {
    return result;
  }

  bool replaced_session = false;
  if (active_session_) {
    replaced_session = true;
    // Release the decoder binding held by a previous session before it is
    // replaced; the bound player can differ from the old session's current
    // player after a src switch.
    MediaWebContentsObserver* observer =
        GetWebContentsImpl()
            ? GetWebContentsImpl()->media_web_contents_observer()
            : nullptr;
    if (pip_decoder_bound_player_id_ &&
        IsPipPlayerAvailable(observer, *pip_decoder_bound_player_id_)) {
      // The decoder leaves the window asynchronously; the new session's
      // overlay must not bind before it is really gone (see
      // ArmDeferredReplaceOverlayBind).
      pip_replace_bind_pending_ = true;
      observer->GetMediaPlayerRemote(*pip_decoder_bound_player_id_)
          ->PipEnable(
              false,
              base::BindOnce(
                  &VideoPictureInPictureWindowControllerImpl::
                      OnPipDecoderSurfaceReleasedExt,
                  weak_factory_.GetWeakPtr(),
                  *pip_decoder_bound_player_id_));
    }
    pip_decoder_bound_player_id_.reset();
    last_bound_surface_widget_id_ = -1;
    pip_decoder_bind_pending_ = false;
    if (active_session_->GetMediaPlayerRemote()) {
      active_session_->GetMediaPlayerRemote()->PipEnable(false,
                                                         base::DoNothing());
    }
    active_session_->Disconnect();
  }

  source_bounds_ = source_bounds;

  active_session_ = std::make_unique<PictureInPictureSession>(
      service, player_id, std::move(player_remote),
      session_remote->InitWithNewPipeAndPassReceiver(), std::move(observer));

  // There can be a window already if this session is replacing an old one,
  // without the old one being closed first.
  if (!window_) {
    window_ =
        GetContentClient()->browser()->CreateWindowForVideoPictureInPicture(
            this);
  }
  DCHECK(window_) << "Picture in Picture requires a valid window.";

  // If the window is closed by the system, then the picture in picture session
  // will end. The renderer must call `StartSession()` again.
  EmbedSurface(surface_id, natural_size);
  // Session replacement (a second video element entering PIP): the ArkUI
  // side matches the pip controller by the stable delegate id, so the new
  // ENTER is answered with REPEAT_OPERATION and NO new native window is
  // delivered. The existing window must switch producers here: the old
  // session's binding was released above, so bind the new session's player
  // to the cached window according to its output mode.
  if (replaced_session && pip_native_window_cache_) {
    OhosVideoOverlayWindow* ohos_window =
        static_cast<OhosVideoOverlayWindow*>(window_.get());
    if (pip_output_mode_ext_ ==
        blink::mojom::PipVideoOutputMode::kDecoderSurface) {
      if (ohos_window->IsBound()) {
        // The previous session kept the overlay compositor bound to the
        // window. Detaching it now would race the async GPU surface
        // release (the r8 freeze), and no capability round will arrive to
        // trigger a deferred rebind. Keep the compositor (EmbedSurface
        // already retargeted the frame sink to the new session) and pin
        // the mode to the actual state; a later src switch reports the
        // decoder mode again and takes the normal compositor->decoder
        // migration path.
        pip_output_mode_ext_ =
            blink::mojom::PipVideoOutputMode::kCompositorSurface;
        // Nothing is handed over: the compositor keeps the window.
        pip_replace_bind_pending_ = false;
        LOG(INFO) << "[ArkWeb PIP] session replace: overlay bound; stay "
                     "compositor";
      } else {
        // The previous session was decoder mode: its codec left the window
        // above, so the window is free; bind the new player now (same
        // producer handover as a 0->0 src-switch rebind).
        if (pip_replace_bind_pending_) {
          LOG(INFO) << "[ArkWeb PIP] session replace: defer decoder rebind "
                       "until release player="
                    << pip_media_player_id_.player_id;
          pip_replace_bind_pending_ = false;
          pip_replace_decoder_bind_pending_ = true;
        } else {
          LOG(INFO) << "[ArkWeb PIP] session replace: rebind decoder player="
                    << pip_media_player_id_.player_id;
          BindDecoderSurfaceForPipPlayerExt();
        }
      }
    } else if (!ohos_window->IsBound()) {
      // The previous session was decoder mode and the new one is
      // compositor: hand the cached window to the overlay compositor (same
      // as a 0->1 migration).
      LOG(INFO) << "[ArkWeb PIP] session replace: bind overlay compositor";
      // The previous session's decoder may still be tearing down on this
      // window; bind from the release completion instead of binding now.
      ArmDeferredReplaceOverlayBind();
    }
    // Compositor mode with the overlay already bound: EmbedSurface
    // retargeted the frame sink, the compositor keeps producing.
  } else if (replaced_session) {
    // No cached window to hand over.
    pip_replace_bind_pending_ = false;
    pip_replace_decoder_bind_pending_ = false;
  }
  SetShowPlayPauseButton(show_play_pause_button);
  if (window_size) {
    *window_size = natural_size;
  }
  if (GetWebContentsImpl()) {
    GetWebContentsImpl()->SetHasPictureInPictureVideo(true);
    GetWebContentsImpl()->AsWebContentsImplExt()->OnPipEvent(PIP_STATE_ENTER);
  }
  return result;
}

void VideoPictureInPictureWindowControllerImpl::OnLeavingPictureInPictureExt(
    bool should_pause_video) {
  DCHECK(active_session_);
  LOG(INFO) << "[ArkWeb PIP] exit " << pip_media_player_id_.player_id << " "
            << pip_media_player_id_.frame_routing_id.child_id << " "
            << pip_media_player_id_.frame_routing_id.frame_routing_id;
  if (!GetWebContentsImpl() || !GetWebContentsImpl()->AsWebContentsImplExt()) {
    LOG(ERROR) << "[ArkWeb PIP] GetWebContentsImpl is null";
    return;
  }
  GetWebContentsImpl()->AsWebContentsImplExt()->OnPip(
      PIP_STATE_EXIT,
      StablePipDelegateId(pip_media_player_id_.frame_routing_id.child_id),
      pip_media_player_id_.frame_routing_id.child_id,
      pip_media_player_id_.frame_routing_id.frame_routing_id, 0, 0);
  GetWebContentsImpl()->AsWebContentsImplExt()->OnPipEvent(PIP_STATE_EXIT);

  // Release the decoder binding before dropping the cached window reference:
  // the restore (PipEnable(false)) rebinds the player bridge to its in-page
  // surface, and only the player that actually holds the binding must be
  // restored. After a src switch the tracked bound player can differ from
  // the session's current player (the bound one may already be destroyed
  // while the current one never entered pip); restoring an unbound player
  // re-sets its in-page surface mid-playback and freezes the picture.
  MediaWebContentsObserver* observer =
      GetWebContentsImpl() ? GetWebContentsImpl()->media_web_contents_observer()
                           : nullptr;
  if (pip_decoder_bound_player_id_) {
    if (IsPipPlayerAvailable(observer, *pip_decoder_bound_player_id_)) {
      observer->GetMediaPlayerRemote(*pip_decoder_bound_player_id_)
          ->PipEnable(false, base::DoNothing());
    } else {
      LOG(WARNING)
          << "[ArkWeb PIP] exit: bound player gone, skip decoder restore";
    }
    pip_decoder_bound_player_id_.reset();
  }
  pip_decoder_bind_pending_ = false;

  // Detach the surface before shutting down the session
  // (detach-before-destroy).
  DetachPipSurfaceExt();
  ReleasePipNativeWindowCacheExt();

  if (!active_session_) {
    return;
  }
  if (active_session_->GetMediaPlayerRemote() && IsPlayerActive() &&
      should_pause_video) {
    // Pause the current video so there is only one video playing at a time.
    active_session_->GetMediaPlayerRemote()->RequestPause(false);
  } else if (!active_session_->GetMediaPlayerRemote()) {
    LOG(WARNING) << "[ArkWeb PIP] exit: session player remote unbound";
  }
  active_session_->Shutdown();
  active_session_ = nullptr;
}

void VideoPictureInPictureWindowControllerImpl::OnPictureInPictureStateChanged(
    const MediaPlayerId& id,
    uint32_t state,
    int32_t width,
    int32_t height) {
  DCHECK(active_session_);
  LOG(INFO) << "[ArkWeb PIP] " << __func__ << " state:" << state << " "
            << id.player_id << " " << id.frame_routing_id.child_id << " "
            << id.frame_routing_id.frame_routing_id;
  // Liveness fallback for a deferred overlay bind. Exit states only clear
  // the wait (never bind on a closing window). Other states resolve only for
  // a different player than the armed one; the primary signal is the GPU hw
  // release event.
  if (pip_overlay_bind_await_hw_release_) {
    if (state == PIP_STATE_EXIT || state == PIP_STATE_HLS_EXIT ||
        state == PIP_STATE_PAGE_CLOSE) {
      pip_overlay_bind_await_hw_release_ = false;
      pip_hw_release_expected_ = false;
      pip_hw_release_observed_ = false;
      pip_hw_release_wait_player_.reset();
      LOG(WARNING) << "[ArkWeb PIP] hw release wait dropped at exit "
                      "(overlay never bound) widget="
                   << pip_session_widget_id_;
    } else if (!pip_hw_release_wait_player_ ||
               id != *pip_hw_release_wait_player_) {
      ResolveHwReleaseWaitExt("pip state change");
    }
  }
  if (!GetWebContentsImpl() || !GetWebContentsImpl()->AsWebContentsImplExt()) {
    LOG(ERROR) << "[ArkWeb PIP] GetWebContentsImpl is null";
    return;
  }
  GetWebContentsImpl()->AsWebContentsImplExt()->OnPip(
      state, StablePipDelegateId(id.frame_routing_id.child_id),
      id.frame_routing_id.child_id, id.frame_routing_id.frame_routing_id, width,
      height);
  // A player change inside an active session (src switch) re-uses the same
  // ArkUI pip window: the stable delegate id above makes WebPattern::CreatePip
  // find the running controller, and the window manager rejects the repeated
  // StartPip, so no fresh native window is delivered. Hand the cached window
  // to the new player when the session renders through the decoder surface;
  // compositor-surface sessions pick the new player up via SetSurfaceId().
  if ((state == PIP_STATE_ENTER || state == PIP_STATE_UPDATE_SURFACE) &&
      active_session_) {
    // Keep the tracked player fresh from the media-stack side: the blink
    // capability update (SetPipOutputModeExt) may arrive after this event.
    pip_media_player_id_ = id;
    if (pip_output_mode_ext_ ==
        blink::mojom::PipVideoOutputMode::kDecoderSurface) {
      if (pip_decoder_bind_pending_) {
        // This media-stack event lands ~10ms after the compositor detach,
        // far too early for the GPU surface release; the deferred rebind
        // fires on the capability round instead (SetPipOutputModeExt).
        LOG(INFO) << "[ArkWeb PIP] decoder rebind held (compositor release "
                     "pending) player="
                  << id.player_id;
      } else if (pip_decoder_bound_player_id_ &&
                 *pip_decoder_bound_player_id_ != id) {
        // Src switch with unprobed capability: this path never binds. The
        // rebind decision belongs to SetPipOutputModeExt. Here we just arm
        // the hw release expectation for the dying codec and install the
        // GPU event subscription before the release can fire.
        EnsureHwVideoReleaseSubscription();
        pip_hw_release_expected_ = true;
        pip_hw_release_observed_ = false;
        LOG(INFO) << "[ArkWeb PIP] decoder rebind deferred to capability "
                     "round (state) player="
                  << id.player_id;
      } else {
        BindDecoderSurfaceForPipPlayerExt();
      }
    }
  }
}

void VideoPictureInPictureWindowControllerImpl::WebContentsDestroyedExt() {
  DCHECK(active_session_);
  LOG(INFO) << "[ArkWeb PIP] Exit " << pip_media_player_id_.player_id << " "
            << pip_media_player_id_.frame_routing_id.child_id << " "
            << pip_media_player_id_.frame_routing_id.frame_routing_id;
  // While the WebContents is being torn down the renderer is no longer
  // reachable, so there is nobody left to notify about leaving PIP. That is
  // expected and must not skip the local cleanup below, which does not depend
  // on the WebContents at all.
  WebContentsImpl* web_contents = GetWebContentsImpl();
  if (web_contents && web_contents->AsWebContentsImplExt()) {
    web_contents->AsWebContentsImplExt()->OnPip(
        PIP_STATE_EXIT,
        StablePipDelegateId(pip_media_player_id_.frame_routing_id.child_id),
        pip_media_player_id_.frame_routing_id.child_id,
        pip_media_player_id_.frame_routing_id.frame_routing_id, 0, 0);
  } else {
    LOG(WARNING) << "[ArkWeb PIP] skip PIP_STATE_EXIT on WebContents teardown, "
                    "web_contents="
                 << (web_contents ? "unreachable" : "null");
  }
  // Detach surface and drop the cached native window on WebContents
  // destruction to prevent UAF and a leaked native window ref. Both calls are
  // null-safe and idempotent.
  DetachPipSurfaceExt();
  ReleasePipNativeWindowCacheExt();
}

void VideoPictureInPictureWindowControllerImpl::SetPipOutputModeExt(
    const MediaPlayerId& player_id,
    blink::mojom::PipVideoOutputMode output_mode) {
  // Liveness fallback: a session update for a different player than the
  // armed one supersedes the wait (the old teardown settled). Same-player
  // rounds arrive within the teardown window and must not resolve it.
  if (pip_overlay_bind_await_hw_release_ &&
      (!pip_hw_release_wait_player_ ||
       player_id != *pip_hw_release_wait_player_)) {
    ResolveHwReleaseWaitExt("session update");
  }
  if (pip_output_mode_ext_ == output_mode) {
    // No mode change: refresh the tracked player id and return; repeated
    // capability reports must not re-trigger a migration.
    bool player_changed = pip_media_player_id_ != player_id;
    LOG(INFO) << "[ArkWeb PIP] SetPipOutputModeExt same mode "
              << static_cast<int>(output_mode) << " player "
              << pip_media_player_id_.player_id << "->" << player_id.player_id
              << " rebind:"
              << ((player_changed || pip_decoder_bind_pending_ ||
                   pip_probe_player_)
                      ? 1
                      : 0);
    pip_media_player_id_ = player_id;
    // Any session update settles an in-flight surface update: the state-11
    // notification of a player-changing src switch is deterministically
    // followed by the capability re-send round (a second session update for
    // the new player), so clearing here covers both orderings. Without this,
    // a later user-initiated PipExit takes the "surface update in flight"
    // branch and keeps the video playing instead of pausing it.
    if (GetWebContentsImpl() && GetWebContentsImpl()->AsWebContentsImplExt()) {
      GetWebContentsImpl()->AsWebContentsImplExt()->SetUpdateSurface(false);
      LOG(INFO) << "[ArkWeb PIP] pip_update_surface_ cleared (same mode)";
    }
    if (active_session_ &&
        output_mode == blink::mojom::PipVideoOutputMode::kDecoderSurface &&
        (player_changed || pip_decoder_bind_pending_ || pip_probe_player_ ||
         // A round for a different player than the bound one must enter even
         // when player_changed is false (state-11-first ordering).
         (pip_decoder_bound_player_id_ &&
          *pip_decoder_bound_player_id_ != player_id))) {
      if (pip_decoder_bind_pending_) {
        // Deferred compositor->decoder rebind: the overlay compositor's GPU
        // surface was released when the mode flipped and the new player's
        // capability report has now arrived (this round), so the window's
        // producer slot is free for the decoder's codec surface.
        pip_decoder_bind_pending_ = false;
        // 0->0 handover: the window's next producer is this decoder.
        pip_hw_release_expected_ = false;
        pip_hw_release_observed_ = false;
        // Hygiene: clear probe (DetachPipSurfaceExt may not have run yet).
        pip_probe_player_.reset();
        LOG(INFO) << "[ArkWeb PIP] decoder deferred rebind executed player="
                  << player_id.player_id;
        // Src switch (hard->hard): no fresh native window is delivered,
        // hand the cached window to the new player.
        BindDecoderSurfaceForPipPlayerExt();
      } else if (pip_probe_player_ && *pip_probe_player_ == player_id) {
        // Capability round of the probed player: a hw decoder re-reports
        // mode 0 -> execute the 0->0 handover rebind. A sw player reports
        // mode 1 and takes the migrate branch below.
        pip_probe_player_.reset();
        pip_hw_release_expected_ = false;
        pip_hw_release_observed_ = false;
        LOG(INFO) << "[ArkWeb PIP] decoder rebind at capability round player="
                  << player_id.player_id;
        BindDecoderSurfaceForPipPlayerExt();
      } else {
        // First decoder-mode update of a different player: the report may
        // be an unprobed default (SupportVideoSurface() reports true before
        // the decoder exists, so sw players also arrive as mode 0). Binding
        // now would mis-record the player as codec owner. Record the probe
        // and wait for the second update (the branch above).
        //
        // Arm the hw release expectation for the dying codec and install
        // the GPU event subscription before the release can fire.
        EnsureHwVideoReleaseSubscription();
        pip_probe_player_ = player_id;
        pip_hw_release_expected_ = true;
        pip_hw_release_observed_ = false;
        LOG(INFO) << "[ArkWeb PIP] decoder rebind deferred (capability "
                     "pending) player="
                  << player_id.player_id;
      }
    }
    return;
  }
  LOG(INFO) << "[ArkWeb PIP] SetPipOutputModeExt migrate "
            << static_cast<int>(pip_output_mode_ext_) << "->"
            << static_cast<int>(output_mode);
  pip_output_mode_ext_ = output_mode;
  pip_media_player_id_ = player_id;
  // A mode migration supersedes any pending probe.
  pip_probe_player_.reset();
  // A new migration supersedes a replace handover that may still be waiting
  // for the previous decoder's release.
  pip_replace_bind_pending_ = false;
  pip_replace_decoder_bind_pending_ = false;
  // A mode migration settles the surface update that set pip_update_surface_
  // (state 11): clear it so a later user-initiated PipExit takes the normal
  // pause path instead of the keep-playing path.
  if (GetWebContentsImpl() && GetWebContentsImpl()->AsWebContentsImplExt()) {
    GetWebContentsImpl()->AsWebContentsImplExt()->SetUpdateSurface(false);
    LOG(INFO) << "[ArkWeb PIP] pip_update_surface_ cleared (migrate)";
  }
  if (!active_session_) {
    return;
  }
  // The pip window is never recreated mid-session; migrations bind against
  // the cached window. Decoder-originated migrations defer the bind until
  // the old producer's teardown is complete.
  if (output_mode == blink::mojom::PipVideoOutputMode::kCompositorSurface) {
    OhosVideoOverlayWindow* ohos_window =
        window_ ? static_cast<OhosVideoOverlayWindow*>(window_.get()) : nullptr;
    if (!ohos_window || ohos_window->IsBound()) {
      return;
    }
    if (!pip_native_window_cache_) {
      LOG(WARNING)
          << "[ArkWeb PIP] migrate to compositor: no cached native window";
      return;
    }
    // Release the decoder binding before the overlay compositor claims the
    // window: PipEnable(false) makes the player bridge restore its original
    // surface. With the pip window no longer recreated on player changes, a
    // mis-probed software player bound through SetVideoSurface would
    // otherwise keep consuming the window the compositor binds to. Release
    // the player that actually holds the binding (it can differ from the
    // current player after a src switch); the bridge destroys the surface
    // mapping during the restore, so drop the stale mapping id as well.
    MediaWebContentsObserver* observer =
        GetWebContentsImpl()
            ? GetWebContentsImpl()->media_web_contents_observer()
            : nullptr;
    if (pip_decoder_bound_player_id_) {
      if (IsPipPlayerAvailable(observer, *pip_decoder_bound_player_id_)) {
        // Bound player still lives (rapid mode flip): defer the overlay bind
        // to the release ack (same as session replace).
        ArmDeferredReplaceOverlayBind();
        observer->GetMediaPlayerRemote(*pip_decoder_bound_player_id_)
            ->PipEnable(false,
                        base::BindOnce(
                            &VideoPictureInPictureWindowControllerImpl::
                                OnPipDecoderSurfaceReleasedExt,
                            weak_factory_.GetWeakPtr(),
                            *pip_decoder_bound_player_id_));
        pip_decoder_bound_player_id_.reset();
        last_bound_surface_widget_id_ = -1;
        // A rapid mode flip back (decoder -> compositor -> decoder) cancels
        // any deferred rebind: the pending bind belongs to the abandoned
        // migration.
        pip_decoder_bind_pending_ = false;
        LOG(INFO) << "[ArkWeb PIP] migrate to compositor: bind deferred "
                     "until decoder release ack";
        return;
      }
      // Src switch destroyed the bound player: its codec is dying
      // asynchronously. Binding now races the teardown
      // (VK_ERROR_SURFACE_LOST_KHR). Defer the bind until the GPU hw release
      // event, with session events as a liveness fallback.
      pip_decoder_bound_player_id_.reset();
      last_bound_surface_widget_id_ = -1;
      pip_decoder_bind_pending_ = false;
      if (pip_hw_release_observed_) {
        // Release already fired before this late capability round: teardown
        // is complete, bind is safe now.
        pip_hw_release_expected_ = false;
        pip_hw_release_observed_ = false;
        RunDeferredOverlayBind("hw release latched");
        return;
      }
      EnsureHwVideoReleaseSubscription();
      pip_overlay_bind_await_hw_release_ = true;
      pip_hw_release_wait_player_ = player_id;
      pip_hw_release_arm_time_ = base::TimeTicks::Now();
      LOG(INFO) << "[ArkWeb PIP] migrate to compositor: bind deferred until "
                   "GPU hw release widget="
                << pip_session_widget_id_;
      return;
    }
    pip_decoder_bind_pending_ = false;
    LOG(INFO) << "[ArkWeb PIP] migrate to compositor";
    if (!ohos_window->SetPipNativeWindow(pip_native_window_cache_,
                                         pip_session_widget_id_)) {
      LOG(ERROR) << "[ArkWeb PIP] migrate to compositor bind failed";
      ohos_window->DetachSurface();
    }
    return;
  }
  // Decoder-surface migration (compositor -> decoder): detach the overlay
  // compositor so a single producer owns the surface, but DEFER the decoder
  // rebind to the new player's capability round. The compositor's GPU
  // surface is released asynchronously (GPU process teardown) and the
  // decoder's codec surface cannot attach while it still owns the window's
  // buffer queue: binding here freezes the picture. The capability report
  // (OnSupportVideoSurfaceChanged -> Fix B re-send -> the second
  // UpdateForArkWeb round) is the decoder-ready signal and arrives well
  // after the GPU release; bind there instead of guessing a delay.
  DetachPipSurfaceExt();
  pip_decoder_bind_pending_ = true;
  LOG(INFO) << "[ArkWeb PIP] decoder bind deferred (compositor release), "
               "player="
            << player_id.player_id;
}

blink::mojom::PipVideoOutputMode
VideoPictureInPictureWindowControllerImpl::GetPipOutputModeExt() const {
  return pip_output_mode_ext_;
}

PipNativeWindowBindResult
VideoPictureInPictureWindowControllerImpl::BindPipNativeWindowExt(
    void* native_window,
    int32_t* session_widget_id) {
  LOG(INFO) << "[ArkWeb PIP] BindPipNativeWindowExt window="
            << "hash" << std::hex << PipWindowTag(native_window) << std::dec
            << " mode=" << static_cast<int>(pip_output_mode_ext_);
  if (session_widget_id) {
    *session_widget_id = -1;
  }
  if (!active_session_) {
    LOG(WARNING) << "[ArkWeb PIP] bind rejected: no active session";
    return PipNativeWindowBindResult::kNoActivePipSession;
  }
  // Cache the window (referenced) for later output-mode migrations. The
  // session widget id allocated here owns the window for the whole session.
  CachePipNativeWindowExt(native_window);
  if (session_widget_id) {
    *session_widget_id = pip_session_widget_id_;
  }
  if (pip_output_mode_ext_ !=
      blink::mojom::PipVideoOutputMode::kCompositorSurface) {
    // Decoder-surface mode (e.g. hardware decode): the caller must keep the
    // existing decoder path; never activate a compositor for the PIP window.
    // If an overlay compositor from a previous compositor-mode session is
    // still bound, detach it now so a single producer owns the surface.
    if (window_) {
      static_cast<OhosVideoOverlayWindow*>(window_.get())->DetachSurface();
    }
    // The caller (CEF OSR delegate) binds the current player to this window
    // through PipEnable(true) + SetVideoSurface(session widget id); track it
    // so the exit path restores the player that actually holds the binding.
    // The id is also recorded as the last issued binding so a state:11 round
    // for the same player does not re-issue the same-id SetVideoSurface and
    // arm the renderer-side recover-skip.
    pip_decoder_bound_player_id_ = pip_media_player_id_;
    last_bound_surface_widget_id_ = pip_session_widget_id_;
    LOG(INFO) << "[ArkWeb PIP] entry decoder bind session_widget="
              << pip_session_widget_id_;
    return PipNativeWindowBindResult::kUseExistingDecoderPath;
  }
  if (!window_ || !native_window) {
    LOG(ERROR) << "[ArkWeb PIP] bind failed: window_=hash" << std::hex
               << PipWindowTag(window_.get()) << " native_window=hash"
               << PipWindowTag(native_window) << std::dec;
    return PipNativeWindowBindResult::kBindFailed;
  }
  OhosVideoOverlayWindow* ohos_window =
      static_cast<OhosVideoOverlayWindow*>(window_.get());
  // ArkUI re-fires the callback with the same window and the same session id
  // after a src switch: the overlay is already presenting into that window,
  // so rebuilding the compositor would only add a teardown/attach cycle (and,
  // on Vulkan, another swapchain recreate) without changing the producer.
  if (pip_session_widget_id_ != -1 &&
      ohos_window->GetBoundWidgetId() == pip_session_widget_id_) {
    LOG(INFO) << "[ArkWeb PIP] compositor already bound to session widget="
              << pip_session_widget_id_;
    return PipNativeWindowBindResult::kBoundCompositorPath;
  }
  if (!ohos_window->SetPipNativeWindow(native_window, pip_session_widget_id_)) {
    LOG(ERROR) << "[ArkWeb PIP] BindPipNativeWindowExt compositor bind failed";
    // Clean up any partial compositor state; no cross-path fallback.
    ohos_window->DetachSurface();
    return PipNativeWindowBindResult::kBindFailed;
  }
  return PipNativeWindowBindResult::kBoundCompositorPath;
}

void VideoPictureInPictureWindowControllerImpl::CachePipNativeWindowExt(
    void* native_window) {
  if (!native_window) {
    return;
  }
  // ArkUI re-fires the PIP window callback on src switches with the same
  // native window. Keep the session id in that case: releasing and
  // reallocating it would hand the decoder/overlay a different id for the
  // same window and reopen the window-swap race this session id exists to
  // remove.
  if (native_window == pip_native_window_cache_ &&
      pip_session_widget_id_ != -1) {
    LOG(INFO) << "[ArkWeb PIP] reuse session widget id="
              << pip_session_widget_id_ << " window=hash" << std::hex
              << PipWindowTag(native_window) << std::dec;
    return;
  }
  ReleasePipNativeWindowCacheExt();
  pip_native_window_cache_ = native_window;
  // Allocate the single tracker id that owns the PIP window for the session.
  // It is released only when the session ends, never by an individual bind
  // (overlay compositor or decoder): the compositor->decoder migration
  // detaches the overlay and then binds the decoder to the SAME id, and on
  // devices with an in-process GPU a released id cannot be resolved again
  // (the decoder shares the browser-process tracker and there is no binder
  // fallback).
  pip_session_widget_id_ =
      NWebNativeWindowTracker::Get()->AddNativeWindowWithRef(native_window);
  LOG(INFO) << "[ArkWeb PIP] session widget id=" << pip_session_widget_id_
            << " window=hash" << std::hex << PipWindowTag(native_window)
            << std::dec;
}

void VideoPictureInPictureWindowControllerImpl::
    ReleasePipNativeWindowCacheExt() {
  if (pip_session_widget_id_ != -1) {
    NWebNativeWindowTracker::Get()->RemoveNativeWindowMappingAndUnref(
        pip_session_widget_id_);
    pip_session_widget_id_ = -1;
  }
  last_bound_surface_widget_id_ = -1;
  pip_native_window_cache_ = nullptr;
}

void VideoPictureInPictureWindowControllerImpl::
    BindDecoderSurfaceForPipPlayerExt() {
  if (!active_session_ || !pip_native_window_cache_ ||
      pip_output_mode_ext_ !=
          blink::mojom::PipVideoOutputMode::kDecoderSurface) {
    return;
  }
  // Any decoder bind supersedes a replace handover that is still waiting for
  // the previous decoder's release.
  pip_replace_decoder_bind_pending_ = false;
  MediaWebContentsObserver* observer =
      GetWebContentsImpl() ? GetWebContentsImpl()->media_web_contents_observer()
                           : nullptr;
  if (!IsPipPlayerAvailable(observer, pip_media_player_id_)) {
    LOG(WARNING) << "[ArkWeb PIP] decoder rebind: player unavailable";
    return;
  }
  // Surface id selection: the session-owned id. It is the only registration
  // for the cached PIP window and stays resolvable for the whole session, so
  // the decoder never binds through an id that a previous detach deleted or
  // that a fresh allocation made GPU-unresolvable.
  if (pip_session_widget_id_ == -1) {
    LOG(WARNING) << "[ArkWeb PIP] decoder rebind: no session widget id";
    return;
  }
  // Idempotent rebind: the same player already bound to the same surface
  // widget must not re-issue PipEnable(true)+SetVideoSurface(). A duplicate
  // set with the same surface id would arm the renderer-side recover-skip
  // (same-id re-set looks like a surface change) and the exit path would
  // then skip the surface recovery, leaving the decoder on the closed PIP
  // window (frozen picture after close/restore).
  if (pip_decoder_bound_player_id_.has_value() &&
      *pip_decoder_bound_player_id_ == pip_media_player_id_ &&
      pip_session_widget_id_ == last_bound_surface_widget_id_) {
    LOG(INFO) << "[ArkWeb PIP] decoder rebind skipped: same binding player="
              << pip_media_player_id_.player_id;
    return;
  }
  LOG(INFO) << "[ArkWeb PIP] decoder rebind player="
            << pip_media_player_id_.player_id
            << " surface_widget=" << pip_session_widget_id_
            << " window=" << pip_native_window_cache_;
  pip_decoder_bound_player_id_ = pip_media_player_id_;
  last_bound_surface_widget_id_ = pip_session_widget_id_;
  observer->GetMediaPlayerRemote(pip_media_player_id_)
      ->PipEnable(true, base::DoNothing());
  observer->GetMediaPlayerRemote(pip_media_player_id_)
      ->SetVideoSurface(pip_session_widget_id_);
}

std::optional<MediaPlayerId>
VideoPictureInPictureWindowControllerImpl::GetActivePipPlayerIdExt() {
  if (!GetWebContentsImpl()) {
    return std::nullopt;
  }
  MediaWebContentsObserver* observer =
      GetWebContentsImpl()->media_web_contents_observer();
  // |pip_media_player_id_| is refreshed by StartSessionExt(), the media-stack
  // state callback and the renderer capability update, so it stays current
  // across src switches even before the session object exists (the ENTER is
  // dispatched before the session is constructed).
  if (!IsPipPlayerAvailable(observer, pip_media_player_id_)) {
    return std::nullopt;
  }
  return pip_media_player_id_;
}

void VideoPictureInPictureWindowControllerImpl::
    ArmDeferredReplaceOverlayBind() {
  pip_replace_bind_pending_ = true;
  LOG(INFO) << "[ArkWeb PIP] replace overlay bind armed, waiting for decoder "
               "release widget="
            << pip_session_widget_id_;
}

void VideoPictureInPictureWindowControllerImpl::
    OnPipDecoderSurfaceReleasedExt(const MediaPlayerId& player_id) {
  LOG(INFO) << "[ArkWeb PIP] decoder surface released player="
            << player_id.player_id;
  if (pip_replace_bind_pending_) {
    pip_replace_bind_pending_ = false;
    RunDeferredOverlayBind("replace");
    return;
  }
  if (!pip_replace_decoder_bind_pending_) {
    return;
  }
  pip_replace_decoder_bind_pending_ = false;
  if (!window_ || !pip_native_window_cache_ || !active_session_) {
    LOG(INFO) << "[ArkWeb PIP] replace decoder rebind skipped: no session";
    return;
  }
  OhosVideoOverlayWindow* ohos_window =
      static_cast<OhosVideoOverlayWindow*>(window_.get());
  if (ohos_window->IsBound()) {
    LOG(INFO) << "[ArkWeb PIP] replace decoder rebind skipped: overlay bound";
    return;
  }
  if (pip_output_mode_ext_ !=
      blink::mojom::PipVideoOutputMode::kDecoderSurface) {
    LOG(INFO) << "[ArkWeb PIP] replace decoder rebind skipped: mode="
              << static_cast<int>(pip_output_mode_ext_);
    return;
  }
  LOG(INFO) << "[ArkWeb PIP] session replace: rebind decoder after release "
               "player="
            << pip_media_player_id_.player_id;
  BindDecoderSurfaceForPipPlayerExt();
}

void VideoPictureInPictureWindowControllerImpl::RunDeferredOverlayBind(
    const char* reason) {
  LOG(INFO) << "[ArkWeb PIP] deferred overlay bind (" << reason
            << ") released widget=" << pip_session_widget_id_;
  if (is_closing_ext_) {
    // Never bind on a closing window.
    LOG(INFO) << "[ArkWeb PIP] deferred overlay bind (" << reason
              << ") skipped: closing";
    return;
  }
  if (!window_ || !pip_native_window_cache_ || !active_session_ ||
      pip_session_widget_id_ == -1) {
    LOG(INFO) << "[ArkWeb PIP] deferred overlay bind (" << reason
              << ") skipped: no window/session";
    return;
  }
  OhosVideoOverlayWindow* ohos_window =
      static_cast<OhosVideoOverlayWindow*>(window_.get());
  if (ohos_window->IsBound()) {
    LOG(INFO) << "[ArkWeb PIP] deferred overlay bind (" << reason
              << ") skipped: already bound";
    return;
  }
  if (pip_output_mode_ext_ !=
      blink::mojom::PipVideoOutputMode::kCompositorSurface) {
    LOG(INFO) << "[ArkWeb PIP] deferred overlay bind (" << reason
              << ") skipped: mode="
              << static_cast<int>(pip_output_mode_ext_);
    return;
  }
  LOG(INFO) << "[ArkWeb PIP] deferred overlay bind (" << reason
            << ") now widget=" << pip_session_widget_id_;
  if (!ohos_window->SetPipNativeWindow(pip_native_window_cache_,
                                       pip_session_widget_id_)) {
    LOG(ERROR) << "[ArkWeb PIP] deferred overlay bind (" << reason
               << ") failed";
    ohos_window->DetachSurface();
  }
}

void VideoPictureInPictureWindowControllerImpl::OnHwVideoGpuReleaseExt() {
  // The event has no decoder identity: latch when expected, resolve armed
  // wait either way.
  if (pip_hw_release_expected_ && !pip_hw_release_observed_) {
    pip_hw_release_observed_ = true;
    LOG(INFO) << "[ArkWeb PIP] GPU hw release observed (latched) widget="
              << pip_session_widget_id_;
  }
  ResolveHwReleaseWaitExt("gpu hw release", /*primary_signal=*/true);
}

void VideoPictureInPictureWindowControllerImpl::ResolveHwReleaseWaitExt(
    const char* reason,
    bool primary_signal) {
  if (!pip_overlay_bind_await_hw_release_) {
    // Not armed: keep latch intact for a later capability round.
    return;
  }
  pip_overlay_bind_await_hw_release_ = false;
  pip_hw_release_expected_ = false;
  pip_hw_release_observed_ = false;
  pip_hw_release_wait_player_.reset();
  base::TimeDelta elapsed =
      base::TimeTicks::Now() - pip_hw_release_arm_time_;
  // Fallback (WARNING) means the primary GPU signal did not arrive in time;
  // primary path logs at INFO.
  if (primary_signal) {
    LOG(INFO) << "[ArkWeb PIP] hw release wait resolved by " << reason
             << " +" << elapsed << " widget=" << pip_session_widget_id_;
  } else {
    LOG(WARNING) << "[ArkWeb PIP] hw release wait resolved by " << reason
                 << " +" << elapsed << " widget=" << pip_session_widget_id_;
  }
  if (pip_output_mode_ext_ !=
      blink::mojom::PipVideoOutputMode::kCompositorSurface) {
    // A later migration moved to decoder path; the overlay bind is obsolete.
    LOG(INFO) << "[ArkWeb PIP] hw release overlay bind skipped: mode="
              << static_cast<int>(pip_output_mode_ext_);
    return;
  }
  RunDeferredOverlayBind(reason);
}

void VideoPictureInPictureWindowControllerImpl::DetachPipSurfaceExt() {
  LOG(INFO) << "[ArkWeb PIP] DetachPipSurfaceExt";
  pip_replace_bind_pending_ = false;
  pip_replace_decoder_bind_pending_ = false;
  pip_overlay_bind_await_hw_release_ = false;
  pip_hw_release_expected_ = false;
  pip_hw_release_observed_ = false;
  pip_hw_release_wait_player_.reset();
  pip_probe_player_.reset();
  if (!window_) {
    return;
  }
  OhosVideoOverlayWindow* ohos_window =
      static_cast<OhosVideoOverlayWindow*>(window_.get());
  ohos_window->DetachSurface();
}

void VideoPictureInPictureWindowControllerImpl::ReassertPipContentGeometryExt(
    const char* reason) {
  if (!window_) {
    return;
  }
  OhosVideoOverlayWindow* ohos_window =
      static_cast<OhosVideoOverlayWindow*>(window_.get());
  ohos_window->RequestGeometryReassert(reason);
}

std::optional<MediaPlayerId> GetPipMediaPlayerIdForWindowBinding(
    WebContents* web_contents,
    int delegate_id,
    int child_id,
    int frame_routing_id) {
  // The ArkUI pip callbacks identify the web frame through a stable
  // delegate id (the video element's frame child id), not the current media
  // player, so the map lookup keyed by player id only works while that
  // player is alive. Prefer the active PIP session's player, which the
  // controller keeps fresh across src switches; fall back to the map lookup
  // for callers without a session.
  if (auto* controller =
          VideoPictureInPictureWindowControllerImpl::FromWebContents(
              web_contents)) {
    if (auto player_id = controller->GetActivePipPlayerIdExt()) {
      return player_id;
    }
  }
  auto* web_contents_impl = static_cast<WebContentsImpl*>(web_contents);
  if (!web_contents_impl || !web_contents_impl->AsWebContentsImplExt()) {
    return std::nullopt;
  }
  bool status = false;
  MediaPlayerId id =
      web_contents_impl->AsWebContentsImplExt()->GetMediaPlayerId(
          delegate_id, child_id, frame_routing_id, status);
  if (!status) {
    return std::nullopt;
  }
  return id;
}

bool VideoPictureInPictureWindowControllerImpl::IsPipSurfaceWidgetIdExt(
    int32_t widget_id) {
  return widget_id > 0 && widget_id == pip_session_widget_id_;
}

bool IsPipSurfaceWidgetIdForWebContents(WebContents* web_contents,
                                        int32_t widget_id) {
  auto* controller =
      VideoPictureInPictureWindowControllerImpl::FromWebContents(web_contents);
  return controller && controller->IsPipSurfaceWidgetIdExt(widget_id);
}
#endif
}  // namespace content
