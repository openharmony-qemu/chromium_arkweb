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

#ifndef ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_PICTURE_IN_PICTURE_OHOS_VIDEO_OVERLAY_WINDOW_H_
#define ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_PICTURE_IN_PICTURE_OHOS_VIDEO_OVERLAY_WINDOW_H_

#include <cstdint>
#include <memory>
#include <optional>

#include "base/time/time.h"
#include "components/viz/common/surfaces/surface_id.h"
#include "content/common/content_export.h"
#include "content/public/browser/media_player_id.h"
#include "content/public/browser/overlay_window.h"
#include "services/media_session/public/cpp/media_image.h"
#include "services/media_session/public/cpp/media_position.h"
#include "ui/compositor/compositor.h"
#include "ui/compositor/compositor_observer.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"

namespace ui {
class Compositor;
class Layer;
}  // namespace ui

namespace viz {
class ParentLocalSurfaceIdAllocator;
}  // namespace viz

namespace content {

class VideoPictureInPictureWindowController;
class WebContents;

// OhosVideoOverlayWindow is the OHOS implementation of VideoOverlayWindow.
// It receives a viz::SurfaceId from the PIP controller and presents it
// to the OHOS PIP native window via a dedicated ui::Compositor.
//
// The native window is delivered through SetPipNativeWindow(), which is
// called asynchronously after the ArkUI PIP system creates the window.
// SetSurfaceId() may be called before or after the native window arrives;
// if the native window is not yet available, the SurfaceId is cached and
// applied when the window arrives.
//
// Rendering pipeline:
//   native_window -> NWebNativeWindowTracker -> gfx::AcceleratedWidget
//   -> ui::Compositor -> root_layer + video_layer -> SetShowSurface(SurfaceId)
//   -> ScheduleDraw
class OhosVideoOverlayWindow : public VideoOverlayWindow,
                               public ui::CompositorObserver {
 public:
  explicit OhosVideoOverlayWindow(
      VideoPictureInPictureWindowController* controller);

  ~OhosVideoOverlayWindow() override;

  // ui::CompositorObserver:
  // Diagnostic only: logs how long it takes from binding the native window to
  // the first committed frame, i.e. how long the PIP window stays without any
  // content (shown as the app-side window background) after a mode switch.
  void OnCompositingDidCommit(ui::Compositor* compositor) override;

  OhosVideoOverlayWindow(const OhosVideoOverlayWindow&) = delete;
  OhosVideoOverlayWindow& operator=(const OhosVideoOverlayWindow&) = delete;

  // Called by the PIP controller to deliver the OHOS PIP native window
  // from ArkUI. Creates the compositor and layer tree, then attempts to
  // attach the cached SurfaceId if one is already available.
  //
  // |widget_id| is the tracker id that the PIP session owns for
  // |native_window| (see VideoPictureInPictureWindowControllerImpl's
  // pip_session_widget_id_). The overlay only consumes it as the compositor's
  // accelerated widget: it must not register or release the mapping, because
  // the session keeps using the same id for decoder-surface binds after this
  // compositor is detached. Returns true on success.
  bool SetPipNativeWindow(void* native_window, int32_t widget_id);

  // Whether a native window is currently bound to the compositor. Used by
  // the controller to decide whether a mode migration needs a fresh bind.
  bool IsBound() const {
    return native_window_widget_ != gfx::kNullAcceleratedWidget;
  }

  // The tracker id of the currently bound native window, or -1 when none.
  // It is the session-owned id the controller passed to SetPipNativeWindow()
  // and stays the same for every bind of that session, so the controller can
  // tell an already-satisfied callback from a real (re)bind.
  int32_t GetBoundWidgetId() const {
    return native_window_widget_ == gfx::kNullAcceleratedWidget
               ? -1
               : static_cast<int32_t>(native_window_widget_);
  }

  // Detaches the surface and tears down the compositor. Called during PIP
  // exit before the native window is destroyed (detach-before-destroy).
  void DetachSurface();

  // Arms a short burst of compositor frames so ReassertBufferGeometry() runs
  // after the window manager finished the relayout reported by |reason|.
  void RequestGeometryReassert(const char* reason);

  // VideoOverlayWindow implementation.
  bool IsActive() const override;
  void Close() override;
  void ShowInactive() override;
  void Hide() override;
  bool IsVisible() const override;
  gfx::Rect GetBounds() override;
  void UpdateNaturalSize(const gfx::Size& natural_size) override;
  void SetPlaybackState(PlaybackState playback_state) override;
  void SetPlayPauseButtonVisibility(bool is_visible) override;
  void SetSkipAdButtonVisibility(bool is_visible) override;
  void SetNextTrackButtonVisibility(bool is_visible) override;
  void SetPreviousTrackButtonVisibility(bool is_visible) override;
  void SetHidePictureInPictureButtonVisibility(bool is_visible) override;
  void SetMicrophoneMuted(bool muted) override;
  void SetCameraState(bool turned_on) override;
  void SetToggleMicrophoneButtonVisibility(bool is_visible) override;
  void SetToggleCameraButtonVisibility(bool is_visible) override;
  void SetHangUpButtonVisibility(bool is_visible) override;
  void SetNextSlideButtonVisibility(bool is_visible) override;
  void SetPreviousSlideButtonVisibility(bool is_visible) override;
  void SetMediaPosition(const media_session::MediaPosition& position) override;
  void SetSourceTitle(const std::u16string& source_title) override;
  void SetFaviconImages(
      const std::vector<media_session::MediaImage>& images) override;
  void SetSurfaceId(const viz::SurfaceId& surface_id) override;

 private:
  // Creates the ui::Compositor, binds it to the session-owned tracker id,
  // and sets up the root layer.
  bool BindNativeWindow(void* native_window, int32_t widget_id);

  // The pip window presents our buffer as (window rect) / (queue buffer
  // geometry), and that geometry is last-writer-wins shared state: the window
  // manager writes the window's own size into it when the window is created or
  // rotated, which collapses the presentation to 1:1 and leaves our
  // content-sized buffer shrunk (~54%) or overflowing (~1.68x). Sampled from
  // every compositor commit; whenever the queue no longer holds the size we
  // publish, write that size back so the window scales it to fill again.
  void ReassertBufferGeometry();

  // The bind body.
  bool DoBindNativeWindow(void* native_window, int32_t widget_id);

  // Reads the window's own buffer geometry. Returns false when the window does
  // not report a usable size.
  bool QueryPipWindowGeometry(void* native_window, gfx::Size* size) const;

  // Attempts to attach the cached SurfaceId to the compositor by creating
  // a video layer, registering the child frame sink, and calling
  // SetShowSurface(). Called when both compositor and SurfaceId are ready.
  void TryAttachSurface();

  // Updates the compositor size using the ParentLocalSurfaceIdAllocator.
  void UpdateCompositorSize();

  // Tears down the compositor, layers, and native window reference.
  void DetachNativeWindow();

  VideoPictureInPictureWindowController* controller_ = nullptr;

  std::unique_ptr<ui::Compositor> compositor_;
  std::unique_ptr<ui::Layer> root_layer_;
  std::unique_ptr<ui::Layer> video_layer_;
  std::unique_ptr<viz::ParentLocalSurfaceIdAllocator>
      local_surface_id_allocator_;
  std::optional<viz::SurfaceId> pending_surface_id_;
  std::optional<viz::FrameSinkId> registered_child_frame_sink_;
  gfx::AcceleratedWidget native_window_widget_ = gfx::kNullAcceleratedWidget;
  // The video's natural size as reported by the renderer.
  gfx::Size natural_size_;
  bool visible_ = false;
  // The native window we are bound to, sampled to detect a relayout that
  // rewrote the queue buffer geometry.
  void* bound_native_window_ = nullptr;
  // Frames left in the burst armed by RequestGeometryReassert().
  int reassert_frames_left_ = 0;
  // False when the compositor runs on the Vulkan swapchain, whose image extent
  // is owned by the WSI (see IsGeometryReassertWanted()).
  bool geometry_reassert_enabled_ = false;
};

// Raw pointers must not be logged. Hashes a native window handle so the
// compositor, GL and adapter logs can still be correlated.
CONTENT_EXPORT uint32_t PipWindowTag(const void* window);

// Factory function called by chrome_content_browser_client.cc.
CONTENT_EXPORT std::unique_ptr<VideoOverlayWindow> CreateOhosVideoOverlayWindow(
    VideoPictureInPictureWindowController* controller);

// Result of binding a PIP native window for a WebContents, dispatched by the
// output mode that the renderer negotiated for the active session.
enum class PipNativeWindowBindResult : int {
  // The session runs in decoder-surface mode (e.g. hardware decode): the
  // caller must keep the existing decoder path (PipEnable +
  // SetVideoSurface); no compositor must be created for the PIP window.
  kUseExistingDecoderPath = 0,
  // The native window was bound to the overlay compositor session: the
  // compositor presents the renderer SurfaceId, the decoder path is not
  // needed.
  kBoundCompositorPath = 1,
  // There is no active video Picture-in-Picture session for the given
  // WebContents; the caller keeps the existing path.
  kNoActivePipSession = 2,
  // The compositor bind failed and partial state was cleaned up; the caller
  // must not fall back to the decoder path (no cross-path fallback).
  kBindFailed = 3,
};

// Binds |native_window| to the video Picture-in-Picture session of
// |web_contents| according to the renderer-reported output mode. Called from
// the CEF OSR delegate when the ArkUI PIP window provides its native window.
//
// On success |*session_widget_id| receives the session-owned tracker id that
// maps to |native_window| (-1 when there is no session to own it). Decoder
// paths must pass that id to SetVideoSurface() instead of allocating a fresh
// tracker id: the session keeps the mapping alive for every later rebind, and
// a fresh id is only registered browser-side, so it cannot be resolved from a
// separate GPU process.
CONTENT_EXPORT PipNativeWindowBindResult
BindArkWebPipNativeWindowForWebContents(WebContents* web_contents,
                                        void* native_window,
                                        int32_t* session_widget_id);

// Resolves the media player that should receive PIP window bindings and PIP
// control events for |web_contents|. The ArkUI pip callbacks identify the web
// frame through a stable delegate id (the WebContents routing id) rather than
// the current media player, so callers must not look the player up by that id
// while players come and go across src switches. Prefers the active PIP
// session's player; falls back to the delegate-id map lookup when no session
// is active.
CONTENT_EXPORT std::optional<MediaPlayerId> GetPipMediaPlayerIdForWindowBinding(
    WebContents* web_contents,
    int delegate_id,
    int child_id,
    int frame_routing_id);

// True when |widget_id| is the PIP session's widget id for the cached PIP
// window. The browser-side video assistant surface bookkeeping must not
// destroy such an id when a player releases or switches its surface: the id
// belongs to the whole session and outlives every player bind.
CONTENT_EXPORT bool IsPipSurfaceWidgetIdForWebContents(
    WebContents* web_contents,
    int32_t widget_id);

}  // namespace content

#endif  // ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_PICTURE_IN_PICTURE_OHOS_VIDEO_OVERLAY_WINDOW_H_
