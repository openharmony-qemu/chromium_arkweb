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
#include "arkweb/chromium_ext/ui/compositor/compositor_utils.h"
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_ARKWEB)
#include "mojo/public/cpp/bindings/sync_call_restrictions.h"
#endif
#include "base/logging.h"
#include "base/task/single_thread_task_runner.h"
#include "base/trace_event/trace_event.h"
#include "components/viz/host/host_frame_sink_client.h"
#include "arkweb/chromium_ext/components/viz/host/host_frame_sink_manager_utils.h"
namespace ui {

namespace {
constexpr uint32_t kRotateNone = 0;
constexpr uint32_t kRotate90 = 90;
constexpr uint32_t kRotate180 = 180;
constexpr uint32_t kRotate270 = 270;

// The GPU pre-rotation direction is opposite to the rotation direction defined by OHOS,
// so a reverse mapping is required.
gfx::OverlayTransform FromHintToOverlayTransform(uint32_t rotation) {
  switch (rotation) {
    case kRotateNone:
      return gfx::OVERLAY_TRANSFORM_NONE;
    case kRotate90:
      return gfx::OVERLAY_TRANSFORM_ROTATE_CLOCKWISE_270;
    case kRotate180:
      return gfx::OVERLAY_TRANSFORM_ROTATE_CLOCKWISE_180;
    case kRotate270:
      return gfx::OVERLAY_TRANSFORM_ROTATE_CLOCKWISE_90;
    default:
      LOG(ERROR) << "Unexpected rotation:" << rotation;
      return gfx::OVERLAY_TRANSFORM_NONE;
  }
}

} // namespace

//LCOV_EXCL_START
CompositorUtils::CompositorUtils(Compositor* compositor) : compositor_(compositor) {}
//LCOV_EXCL_STOP

#if BUILDFLAG(ARKWEB_SYNC_RENDER)
void CompositorUtils::SetDrawRect(const gfx::Rect& new_rect) {
  if (compositor_->display_private_) {
    TRACE_EVENT0("viz", "CompositorExt::SetDrawRect");
    mojo::SyncCallRestrictions::ScopedAllowSyncCall scoped_allow_sync_call;
    compositor_->display_private_->SetDrawRect(new_rect);
  }
}

void CompositorUtils::SetDrawMode(const int32_t& mode) {
  drawMode_ = mode;
  if (compositor_->display_private_) {
    TRACE_EVENT0("viz", "Compositor::SetDrawMode");
    mojo::SyncCallRestrictions::ScopedAllowSyncCall scoped_allow_sync_call;
    compositor_->display_private_->SetDrawMode(mode);
  }
}
#endif

//LCOV_EXCL_START
#if BUILDFLAG(ARKWEB_SAME_LAYER)
void CompositorUtils::SetNativeInnerWeb(bool isInnerWeb) {
  isInnerWeb_ = isInnerWeb;
  if (compositor_->display_private_) {
    compositor_->display_private_->SetNativeInnerWeb(isInnerWeb);
  }
}
#endif
//LCOV_EXCL_STOP

#if BUILDFLAG(ARKWEB_VSYNC_SCHEDULE)
void CompositorUtils::SetBypassVsyncCondition(int32_t condition) {
  condition_ = condition;
  if (compositor_->display_private_) {
    compositor_->display_private_->SetBypassVsyncCondition(condition);
  }
}
#endif

//LCOV_EXCL_START
#if BUILDFLAG(ARKWEB_COMPOSITE_RENDER)
void CompositorUtils::SetShouldFrameSubmissionBeforeDraw(bool should) {
  if (compositor_->display_private_) {
    TRACE_EVENT0("viz", "CompositorExt::SetShouldFrameSubmissionBeforeDraw");
    mojo::SyncCallRestrictions::ScopedAllowSyncCall scoped_allow_sync_call;
    compositor_->display_private_->SetShouldFrameSubmissionBeforeDraw(should);
  }
}
#endif  // BUILDFLAG(ARKWEB_COMPOSITE_RENDER)

#if BUILDFLAG(ARKWEB_INPUT_EVENTS)
void CompositorUtils::SendInternalBeginFrame() {
  compositor_->context_factory_->SendInternalBeginFrame(compositor_->frame_sink_id());
}
#endif  // BUILDFLAG(ARKWEB_INPUT_EVENTS)

#if BUILDFLAG(ARKWEB_OCCLUDED_OPT)
void CompositorUtils::SetEnableLowerFrameRate(bool enabled) {
  compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils->SetEnableLowerFrameRate(
      enabled, compositor_->frame_sink_id());
}

void CompositorUtils::SetEnableHalfFrameRate(bool enabled) {
  compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils->SetEnableHalfFrameRate(
      enabled, compositor_->frame_sink_id());
}

void CompositorUtils::EvictFrameBackBuffers() {
  compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils->EvictFrameBackBuffers(
      compositor_->frame_sink_id());
}
#endif

#if BUILDFLAG(ARKWEB_CLEAN_BUFFERS_WHEN_INVISIBLE)
void CompositorUtils::SetIfNeedCleanBuffers(bool need_clean_buffers)
{
  if (!compositor_ || !compositor_->context_factory_ ||
      !compositor_->context_factory_->GetHostFrameSinkManager() ||
      !compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils) {
    return;
  }
  TRACE_EVENT1("viz", "CompositorUtils::SetIfNeedCleanBuffers ", "need_clean_buffers:", need_clean_buffers);
  compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils->SetIfNeedCleanBuffers(
      compositor_->frame_sink_id(), need_clean_buffers);
}
#endif

#if BUILDFLAG(ARKWEB_OFFLINE_WEB_EVICT_BACK_BUFFERS)
void CompositorUtils::SetIsOfflineWebComponentInactive(bool is_inactive) {
  compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils->SetIsOfflineWebComponentInactive(
      is_inactive, compositor_->frame_sink_id());
}
#endif

bool CompositorUtils::IsValidManagerUtils() {
  return compositor_ && compositor_->context_factory_ &&
         compositor_->context_factory_->GetHostFrameSinkManager() &&
         compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils;
}

void CompositorUtils::DiscardCompositingResources() {
  if (IsValidManagerUtils()) {
    compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils->
      DiscardCompositingResources(compositor_->frame_sink_id());
  }
}

void CompositorUtils::UpdateFocusAndScreenStatus(
    bool is_focused, bool is_single_screen) {
  SetCachedFocusAndScreenStatus(is_focused, is_single_screen);
  if (IsValidManagerUtils()) {
    compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils->
        UpdateFocusAndScreenStatus(
            is_focused, is_single_screen, compositor_->frame_sink_id());
  }
}

void CompositorUtils::SetCachedFocusAndScreenStatus(
    bool is_focused, bool is_single_screen) {
  LOG(INFO) << "SetCachedFocusAndScreenStatus is_focused: " << is_focused << ", is_single_screen: " << is_single_screen;
  is_focused_ = is_focused;
  is_single_screen_ = is_single_screen;
}

#if BUILDFLAG(ARKWEB_VIDEO_LTPO)
void CompositorUtils::UpdateVSyncFrequency() {
  compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils->UpdateVSyncFrequency(
      compositor_->frame_sink_id());
}

void CompositorUtils::ResetVSyncFrequency() {
  compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils->ResetVSyncFrequency(
      compositor_->frame_sink_id());
}
#endif

#if BUILDFLAG(IS_ARKWEB) && BUILDFLAG(ARKWEB_PERFORMANCE_JITTER)
void CompositorUtils::SetCurrentFrameSinkId(const viz::FrameSinkId& id) {
  if (compositor_->display_private_) {
    compositor_->display_private_->SetCurrentFrameSinkId(id);
  } else {
    LOG(ERROR) << "Compositor::SetCurrentDisplay display_private error";
  }
}
#endif

#if BUILDFLAG(ARKWEB_MAXIMIZE_RESIZE)
void CompositorUtils::DisableSwapUntilMaximized() {
  if (compositor_->display_private_) {
    compositor_->display_private_->DisableSwapUntilMaximized();
  }
}

#endif  // ARKWEB_MAXIMIZE_RESIZE

#if BUILDFLAG(ARKWEB_PIP)
void CompositorUtils::SetPipActive(bool active) {
  if (!compositor_ || !compositor_->context_factory_ ||
      !compositor_->context_factory_->GetHostFrameSinkManager() ||
      !compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils) {
    return;
  }
  compositor_->context_factory_->GetHostFrameSinkManager()->managerUtils->SetPipActive(
    active, compositor_->frame_sink_id());
}

void CompositorUtils::SetTransformHint(uint32_t rotation) {
#if BUILDFLAG(IS_ARKWEB)
  auto& props = OHOS::NWeb::OhosAdapterHelper::GetInstance()
                    .GetSystemPropertiesInstance();
  if (props.GetStringParameter("web.ohos.dss.rotation", "false") == "false") {
    LOG(DEBUG) << "[DSS-DUAL] DSS rotation disabled by web.ohos.dss.rotation=false";
    return;
  }
#endif
  if (!compositor_) {
    return;
  }
  gfx::OverlayTransform transform = FromHintToOverlayTransform(rotation);
  compositor_->SetDisplayTransformHint(transform);
}

#endif

#if BUILDFLAG(ARKWEB_DFX_DUMP)
void CompositorUtils::SetAsyncStackId(uint64_t stackId) {
  stackId_ = stackId;
  if (compositor_->display_private_) {
    compositor_->display_private_->SetAsyncStackId(stackId);
  }
}
#endif
//LCOV_EXCL_STOP

} // namespace ui