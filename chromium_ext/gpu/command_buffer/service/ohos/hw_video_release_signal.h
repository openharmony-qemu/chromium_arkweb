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

#ifndef GPU_COMMAND_BUFFER_SERVICE_OHOS_HW_VIDEO_RELEASE_SIGNAL_H_
#define GPU_COMMAND_BUFFER_SERVICE_OHOS_HW_VIDEO_RELEASE_SIGNAL_H_

#include "base/functional/callback.h"
#include "base/no_destructor.h"
#include "base/synchronization/lock.h"

namespace gpu {

// Process-wide relay for the GPU-side "hw video resources released" event.
// Raised at the tail of HwVideoNativeBufferGLOwner release paths (the latest
// observable point of a hw decoder teardown). GpuServiceImpl registers a
// mojo forwarder to the browser; without one, Notify() is a no-op.
class HwVideoReleaseSignal {
 public:
  static HwVideoReleaseSignal* Get() {
    static base::NoDestructor<HwVideoReleaseSignal> instance;
    return instance.get();
  }

  void SetForwarder(base::RepeatingClosure forwarder) {
    base::AutoLock lock(lock_);
    forwarder_ = std::move(forwarder);
  }

  void Notify() {
    base::RepeatingClosure forwarder;
    {
      base::AutoLock lock(lock_);
      forwarder = forwarder_;
    }
    if (forwarder) {
      forwarder.Run();
    }
  }

 private:
  friend class base::NoDestructor<HwVideoReleaseSignal>;

  HwVideoReleaseSignal() = default;
  ~HwVideoReleaseSignal() = default;

  base::Lock lock_;
  base::RepeatingClosure forwarder_;
};

}  // namespace gpu

#endif  // GPU_COMMAND_BUFFER_SERVICE_OHOS_HW_VIDEO_RELEASE_SIGNAL_H_
