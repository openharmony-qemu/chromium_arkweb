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
#ifndef CONTENT_BROWSER_PICTURE_IN_PICTURE_PICTURE_IN_PICTURE_SESSION_H_
#error \
    "This file must be included from picture_in_picture_session.cc"
#endif
#include "arkweb/build/features/features.h"
#include "base/logging.h"
#include "content/browser/picture_in_picture/picture_in_picture_service_impl.h"
#include "content/browser/picture_in_picture/video_picture_in_picture_window_controller_impl.h"

namespace content {

#if BUILDFLAG(ARKWEB_PIP)
void PictureInPictureSession::UpdateForArkWeb(
    uint32_t player_id,
    mojo::PendingAssociatedRemote<media::mojom::MediaPlayer> player_remote,
    const viz::SurfaceId& surface_id,
    const gfx::Size& natural_size,
    bool show_play_pause_button,
    blink::mojom::PipVideoOutputMode output_mode) {
  // Refresh the embedded SurfaceId first so that a mode migration triggered
  // by SetPipOutputModeExt() binds the freshest pending SurfaceId.
  LOG(INFO) << "[ArkWeb PIP] session UpdateForArkWeb player=" << player_id
            << " mode=" << static_cast<int>(output_mode);
  Update(player_id, std::move(player_remote), surface_id, natural_size,
         show_play_pause_button);
  GetController().SetPipOutputModeExt(
      MediaPlayerId(service_->render_frame_host().GetGlobalId(), player_id),
      output_mode);
}
#endif  // BUILDFLAG(ARKWEB_PIP)

}  // namespace content
