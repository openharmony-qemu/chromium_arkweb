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

#include "arkweb/chromium_ext/content/browser/picture_in_picture/ohos_video_overlay_window.h"

#include "arkweb/ohos_adapter_ndk/ohos_adapter_helper_ext.h"

#include <utility>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/hash/hash.h"
#include "base/logging.h"
#include "base/memory/raw_ptr.h"
#include "base/task/single_thread_task_runner.h"
#include "cc/layers/deadline_policy.h"
#include "components/viz/common/surfaces/parent_local_surface_id_allocator.h"
#include "components/viz/common/surfaces/surface_id.h"
#include "gpu/config/gpu_finch_features.h"
#include "content/browser/picture_in_picture/video_picture_in_picture_window_controller_impl.h"
#include "content/public/browser/context_factory.h"
#include "content/public/browser/web_contents.h"
#include "gpu/ipc/common/nweb_native_window_tracker.h"
#include "arkweb/ohos_adapter_ndk/graphic_adapter/window_adapter_impl.h"
#include "services/media_session/public/cpp/media_image.h"
#include "services/media_session/public/cpp/media_position.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/compositor/compositor.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/native_ui_types.h"

namespace content {

namespace {

constexpr gfx::Size kDefaultPipWindowSize(320, 180);

// Frames kept drawing after a relayout was signalled: the window manager
// finishes its rect computation a few milliseconds after the event and only
// then rewrites the queue buffer geometry, so the fixed-size check has to run
// once more after that point. Frame based, no wall-clock timer.
constexpr int kReassertFrames = 6;

// The buffer queue geometry this workaround keeps rewriting is only the
// presentation size on the GL/EGL path: the EGL surface is allocated at the
// queue geometry, so a window manager rewrite during a relayout leaves our
// drawing in a corner of an oversized buffer. The Vulkan swapchain owns its
// image extent (the WSI recreates it on rotation), so the rewrite cannot break
// the presentation there and the whole mechanism stays disabled.
bool IsGeometryReassertWanted() {
  return !features::IsUsingVulkan();
}

gfx::Size NormalizePipSize(const gfx::Size& size) {
  return size.IsEmpty() ? kDefaultPipWindowSize : size;
}

}  // namespace

// Never log a raw pointer; hash the handle instead.
uint32_t PipWindowTag(const void* window) {
  return static_cast<uint32_t>(base::FastHash(base::byte_span_from_ref(window)));
}

OhosVideoOverlayWindow::OhosVideoOverlayWindow(
    VideoPictureInPictureWindowController* controller)
    : controller_(controller), natural_size_(kDefaultPipWindowSize) {
  LOG(INFO) << "[ArkWeb PIP] OhosVideoOverlayWindow created";
}

OhosVideoOverlayWindow::~OhosVideoOverlayWindow() {
  DetachNativeWindow();
  LOG(INFO) << "[ArkWeb PIP] OhosVideoOverlayWindow destroyed";
}

bool OhosVideoOverlayWindow::SetPipNativeWindow(void* native_window,
                                                int32_t widget_id) {
  return BindNativeWindow(native_window, widget_id);
}

bool OhosVideoOverlayWindow::BindNativeWindow(void* native_window,
                                              int32_t widget_id) {
  return DoBindNativeWindow(native_window, widget_id);
}

bool OhosVideoOverlayWindow::QueryPipWindowGeometry(void* native_window,
                                                    gfx::Size* size) const {
  if (!native_window || !size) {
    return false;
  }
  int32_t height = 0;
  int32_t width = 0;
  const int32_t ret =
      OHOS::NWeb::WindowAdapterNdkImpl::GetInstance()
          .NativeWindowGetBufferGeometryProbe(native_window, &height, &width);
  if (ret != 0 || width <= 0 || height <= 0) {
    return false;
  }
  *size = gfx::Size(width, height);
  return true;
}

bool OhosVideoOverlayWindow::DoBindNativeWindow(void* native_window,
                                                int32_t widget_id) {
  if (!native_window) {
    LOG(ERROR) << "[ArkWeb PIP] OhosVideoOverlayWindow bind null native window";
    return false;
  }
  if (widget_id <= 0) {
    LOG(ERROR) << "[ArkWeb PIP] OhosVideoOverlayWindow bind invalid widget id="
               << widget_id;
    return false;
  }

  // A re-bind swaps the native window of a live session (ArkUI re-fires the
  // PIP callback on every source switch). DetachNativeWindow() normally
  // clears the pending surface, but here the surface belongs to the new
  // player and must survive the swap so TryAttachSurface() can attach it to
  // the fresh compositor below; losing it leaves the new compositor with no
  // child frame sink and no video (solid root layer only).
  std::optional<viz::SurfaceId> surface_to_keep = pending_surface_id_;
  if (native_window_widget_ != gfx::kNullAcceleratedWidget) {
    DetachNativeWindow();
  }
  pending_surface_id_ = std::move(surface_to_keep);

  bound_native_window_ = native_window;

  // The session owns the tracker mapping and its window reference; the
  // overlay only consumes the id as the compositor's accelerated widget.
  native_window_widget_ =
      static_cast<gfx::AcceleratedWidget>(static_cast<uint32_t>(widget_id));
  geometry_reassert_enabled_ = IsGeometryReassertWanted();
  LOG(INFO) << "[ArkWeb PIP] OhosVideoOverlayWindow bind widget="
            << native_window_widget_
            << " window=hash" << std::hex << PipWindowTag(native_window)
            << std::dec << " video=" << natural_size_.ToString()
            << " reassert=" << (geometry_reassert_enabled_ ? "on" : "off");

  auto* context_factory = GetContextFactory();
  if (!context_factory) {
    LOG(ERROR) << "[ArkWeb PIP] OhosVideoOverlayWindow missing context factory";
    DetachNativeWindow();
    return false;
  }

  compositor_ = std::make_unique<ui::Compositor>(
      context_factory->AllocateFrameSinkId(), context_factory,
      base::SingleThreadTaskRunner::GetCurrentDefault(),
      false /* enable_pixel_canvas */,
      false /* use_external_begin_frame_control */);
  compositor_->SetAcceleratedWidget(native_window_widget_);
  compositor_->AddObserver(this);

  root_layer_ = std::make_unique<ui::Layer>(ui::LAYER_SOLID_COLOR);
  root_layer_->SetColor(SK_ColorBLACK);
  root_layer_->SetFillsBoundsOpaquely(true);
  root_layer_->SetBounds(gfx::Rect(NormalizePipSize(natural_size_)));

  compositor_->SetRootLayer(root_layer_.get());
  UpdateCompositorSize();
  compositor_->SetVisible(true);
  compositor_->ScheduleDraw();

  visible_ = true;
  TryAttachSurface();

  // The window manager writes its own size into the queue buffer geometry while
  // it creates the window; the burst publishes our content size once that
  // creation has settled, so the window scales our buffer to fill from the very
  // first frame.
  RequestGeometryReassert("bind");

  return true;
}

void OhosVideoOverlayWindow::DetachSurface() {
  DetachNativeWindow();
}

void OhosVideoOverlayWindow::DetachNativeWindow() {
  bound_native_window_ = nullptr;
  reassert_frames_left_ = 0;

  if (compositor_ && registered_child_frame_sink_) {
    compositor_->RemoveChildFrameSink(*registered_child_frame_sink_);
    registered_child_frame_sink_.reset();
  }

  if (compositor_) {
    compositor_->SetRootLayer(nullptr);
    compositor_->SetVisible(false);
    if (native_window_widget_ != gfx::kNullAcceleratedWidget) {
      // Release the accelerated widget explicitly before destroying the
      // compositor so the GPU surface stops presenting to the native window
      // as early as possible: a decoder binding (compositor->decoder mode
      // migration) must not race the still-attached GPU producer for the
      // window's buffer queue.
      gfx::AcceleratedWidget released = compositor_->ReleaseAcceleratedWidget();
      DCHECK_EQ(released, native_window_widget_);
      LOG(INFO) << "[ArkWeb PIP] overlay release accelerated widget="
                << released;
    }
    compositor_->RemoveObserver(this);
    compositor_.reset();
  }

  video_layer_.reset();
  root_layer_.reset();

  if (native_window_widget_ != gfx::kNullAcceleratedWidget) {
    // The tracker mapping and its window reference belong to the PIP session,
    // which releases them when the session ends. A decoder bind that follows
    // this detach (compositor->decoder migration) reuses the very same id and
    // must still resolve, including on devices with an in-process GPU where
    // there is no binder fallback.
    native_window_widget_ = gfx::kNullAcceleratedWidget;
  }

  pending_surface_id_.reset();
}

void OhosVideoOverlayWindow::OnCompositingDidCommit(
    ui::Compositor* /*compositor*/) {
  ReassertBufferGeometry();
  if (reassert_frames_left_ > 0) {
    --reassert_frames_left_;
    if (compositor_ && reassert_frames_left_ > 0) {
      compositor_->ScheduleDraw();
    }
  }
}

void OhosVideoOverlayWindow::ReassertBufferGeometry() {
  if (!compositor_ || !bound_native_window_ || !geometry_reassert_enabled_) {
    return;
  }
  const gfx::Size content = NormalizePipSize(natural_size_);
  if (content.IsEmpty()) {
    return;
  }
  gfx::Size geometry;
  if (!QueryPipWindowGeometry(bound_native_window_, &geometry)) {
    return;
  }
  if (geometry == content) {
    return;
  }
  // The queue geometry changed away from the content size: the window
  // manager rewrote it during a relayout. Write the content size back so the
  // next presented buffer re-establishes the fit scaling; the layers and the
  // compositor already render at this size, so no further refresh is needed.
  const int32_t ret =
      OHOS::NWeb::WindowAdapterNdkImpl::GetInstance()
          .NativeWindowSetBufferGeometry(bound_native_window_,
                                         content.width(), content.height());
  LOG(INFO) << "[ArkWeb PIP][SIZE] reassert queue=" << geometry.ToString()
            << " -> " << content.ToString() << " ret=" << ret
            << " widget=" << native_window_widget_;
}

void OhosVideoOverlayWindow::RequestGeometryReassert(const char* reason) {
  if (!compositor_ || !bound_native_window_ || !geometry_reassert_enabled_) {
    return;
  }
  reassert_frames_left_ = kReassertFrames;
  LOG(INFO) << "[ArkWeb PIP][SIZE] reassert armed by " << reason
            << " widget=" << native_window_widget_;
  // Draw a short burst so OnCompositingDidCommit() keeps sampling the queue
  // geometry while the window manager finishes the relayout.
  compositor_->ScheduleDraw();
}

void OhosVideoOverlayWindow::UpdateCompositorSize() {
  if (!compositor_) {
    return;
  }
  if (!local_surface_id_allocator_) {
    local_surface_id_allocator_ =
        std::make_unique<viz::ParentLocalSurfaceIdAllocator>();
  }
  local_surface_id_allocator_->GenerateId();
  gfx::Size compositor_size = NormalizePipSize(natural_size_);
  LOG(INFO) << "[ArkWeb PIP][SIZE] compositor=" << compositor_size.ToString()
            << " widget=" << native_window_widget_;
  compositor_->SetScaleAndSize(
      1.0f, compositor_size,
      local_surface_id_allocator_->GetCurrentLocalSurfaceId());
}

void OhosVideoOverlayWindow::TryAttachSurface() {
  if (!compositor_ || !root_layer_ || !pending_surface_id_) {
    return;
  }

  if (!video_layer_) {
    video_layer_ = std::make_unique<ui::Layer>(ui::LAYER_SOLID_COLOR);
    video_layer_->SetBounds(gfx::Rect(NormalizePipSize(natural_size_)));
    video_layer_->SetFillsBoundsOpaquely(true);
    root_layer_->Add(video_layer_.get());
  }

  const viz::FrameSinkId child_frame_sink =
      pending_surface_id_->frame_sink_id();
  if (registered_child_frame_sink_ &&
      registered_child_frame_sink_ != child_frame_sink) {
    compositor_->RemoveChildFrameSink(*registered_child_frame_sink_);
    registered_child_frame_sink_.reset();
  }

  if (!registered_child_frame_sink_) {
    compositor_->AddChildFrameSink(child_frame_sink);
    registered_child_frame_sink_ = child_frame_sink;
    LOG(INFO) << "[ArkWeb PIP] OhosVideoOverlayWindow add child frame sink "
              << child_frame_sink.ToString();
  }

  // The window keeps the video's aspect ratio, so stretching the child surface
  // over the full output size does not distort it; it lets the renderer surface
  // follow the window's pixel size without a renderer-side size negotiation.
  video_layer_->SetShowSurface(*pending_surface_id_,
                               NormalizePipSize(natural_size_), SK_ColorBLACK,
                               cc::DeadlinePolicy::UseDefaultDeadline(),
                               true /* stretch_content_to_fill_bounds */);
  compositor_->ScheduleDraw();
}

bool OhosVideoOverlayWindow::IsActive() const {
  return visible_;
}

void OhosVideoOverlayWindow::Close() {
  LOG(INFO) << "[ArkWeb PIP] OhosVideoOverlayWindow::Close";
  visible_ = false;
  DetachNativeWindow();
}

void OhosVideoOverlayWindow::ShowInactive() {
  visible_ = true;
  if (compositor_) {
    compositor_->SetVisible(true);
    compositor_->ScheduleDraw();
  }
}

void OhosVideoOverlayWindow::Hide() {
  visible_ = false;
  if (compositor_) {
    compositor_->SetVisible(false);
  }
}

bool OhosVideoOverlayWindow::IsVisible() const {
  return visible_;
}

gfx::Rect OhosVideoOverlayWindow::GetBounds() {
  return gfx::Rect(NormalizePipSize(natural_size_));
}

void OhosVideoOverlayWindow::UpdateNaturalSize(const gfx::Size& natural_size) {
  natural_size_ = NormalizePipSize(natural_size);
  if (root_layer_) {
    root_layer_->SetBounds(gfx::Rect(natural_size_));
  }
  if (video_layer_) {
    video_layer_->SetBounds(gfx::Rect(natural_size_));
  }
  UpdateCompositorSize();
  TryAttachSurface();
}

void OhosVideoOverlayWindow::SetPlaybackState(PlaybackState playback_state) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetPlayPauseButtonVisibility(bool is_visible) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetSkipAdButtonVisibility(bool is_visible) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetNextTrackButtonVisibility(bool is_visible) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetPreviousTrackButtonVisibility(bool is_visible) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetHidePictureInPictureButtonVisibility(
    bool is_visible) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetMicrophoneMuted(bool muted) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetCameraState(bool turned_on) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetToggleMicrophoneButtonVisibility(
    bool is_visible) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetToggleCameraButtonVisibility(bool is_visible) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetHangUpButtonVisibility(bool is_visible) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetNextSlideButtonVisibility(bool is_visible) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetPreviousSlideButtonVisibility(bool is_visible) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetMediaPosition(
    const media_session::MediaPosition& position) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetSourceTitle(
    const std::u16string& source_title) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetFaviconImages(
    const std::vector<media_session::MediaImage>& images) {
  // OHOS PIP window manages its own controls.
}

void OhosVideoOverlayWindow::SetSurfaceId(const viz::SurfaceId& surface_id) {
  if (!surface_id.is_valid()) {
    LOG(ERROR) << "[ArkWeb PIP] OhosVideoOverlayWindow invalid surface id";
    return;
  }
  pending_surface_id_ = surface_id;
  LOG(INFO) << "[ArkWeb PIP] OhosVideoOverlayWindow::SetSurfaceId"
            << " surface_id=" << surface_id.ToString();
  TryAttachSurface();
}

// Factory function called by chrome_content_browser_client.cc.
std::unique_ptr<VideoOverlayWindow> CreateOhosVideoOverlayWindow(
    VideoPictureInPictureWindowController* controller) {
  return std::make_unique<OhosVideoOverlayWindow>(controller);
}

// Binds a native window to the video Picture-in-Picture session of the given
// WebContents, dispatched by the session output mode. Called from the CEF OSR
// delegate.
PipNativeWindowBindResult BindArkWebPipNativeWindowForWebContents(
    WebContents* web_contents,
    void* native_window,
    int32_t* session_widget_id) {
  if (session_widget_id) {
    *session_widget_id = -1;
  }
  if (!web_contents) {
    return PipNativeWindowBindResult::kNoActivePipSession;
  }

  auto* controller =
      VideoPictureInPictureWindowControllerImpl::FromWebContents(web_contents);
  if (!controller) {
    return PipNativeWindowBindResult::kNoActivePipSession;
  }

  return controller->BindPipNativeWindowExt(native_window, session_widget_id);
}

}  // namespace content
