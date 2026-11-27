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
#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_MODULES_MEDIASTREAM_WEB_MEDIA_PLAYER_MS_H_
#error \
    "This file must be included from web_media_player_ms.cc"
#endif
#include "arkweb/build/features/features.h"
#include "base/logging.h"
#include "base/threading/thread_checker.h"
#include "third_party/blink/public/web/modules/mediastream/web_media_player_ms.h"

namespace blink {

#if BUILDFLAG(ARKWEB_PIP)
void WebMediaPlayerMS::PipEnable(bool enable) {
  DCHECK_CALLED_ON_VALID_THREAD(thread_checker_);
  // The decoder of a capture stream feeds the compositor, it never owns the PIP
  // native window, so there is nothing to detach here. Log the call so a
  // missing handover can be told apart from a call that never arrived.
  LOG(INFO) << "[ArkWeb PIP] WebMediaPlayerMS::PipEnable(" << enable << ")";
}

void WebMediaPlayerMS::PipEnable(bool enable, base::OnceClosure done_cb) {
  PipEnable(enable);
  // An ordered release waits for the decoder to leave the PIP window. This
  // player never entered it, so the handover is already complete.
  if (done_cb) {
    std::move(done_cb).Run();
  }
}
#endif  // BUILDFLAG(ARKWEB_PIP)

}  // namespace blink
