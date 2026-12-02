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

#include "arkweb/chromium_ext/content/renderer/renderer_blink_platform_impl_ext.h"

#include <utility>

#include "content/renderer/render_thread_impl.h"
#include "third_party/blink/public/platform/scheduler/web_thread_scheduler.h"

namespace content {
RendererBlinkPlatformImplExt::RendererBlinkPlatformImplExt(
    blink::scheduler::WebThreadScheduler* main_thread_scheduler,
    scoped_refptr<base::SingleThreadTaskRunner> io_thread_task_runner)
    : RendererBlinkPlatformImpl(main_thread_scheduler,
                                std::move(io_thread_task_runner)) {}

#if BUILDFLAG(ARKWEB_READER_MODE)
const blink::mojom::ReaderModeConfig*
RendererBlinkPlatformImplExt::GetReaderModeConfig() {
  if (auto* render_thread_impl = RenderThreadImpl::current()) {
    return render_thread_impl->GetReaderModeConfig();
  }
  return nullptr;
}
#endif
}  // namespace content
