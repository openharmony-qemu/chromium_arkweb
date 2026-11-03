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

#ifndef ARKWEB_CHROMIUM_EXT_COMPONENTS_VIZ_HOST_HW_VIDEO_RELEASE_OBSERVER_H_
#define ARKWEB_CHROMIUM_EXT_COMPONENTS_VIZ_HOST_HW_VIDEO_RELEASE_OBSERVER_H_

#include "base/functional/callback.h"
#include "base/no_destructor.h"
#include "base/sequence_checker.h"

namespace viz {

// Browser-side relay for the GPU-side "hw video resources released" event.
// Lives at the viz-host layer (GpuHostImpl cannot depend on content/browser);
// the content-side pip code installs a subscriber that fans out to pip
// controllers. All methods must be called on the UI thread.
class HwVideoReleaseObserverRegistry {
 public:
  static HwVideoReleaseObserverRegistry* Get() {
    static base::NoDestructor<HwVideoReleaseObserverRegistry> instance;
    return instance.get();
  }

  void SetSubscriber(base::RepeatingClosure subscriber) {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
    subscriber_ = std::move(subscriber);
  }

  void Notify() {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
    if (subscriber_) {
      subscriber_.Run();
    }
  }

 private:
  friend class base::NoDestructor<HwVideoReleaseObserverRegistry>;

  HwVideoReleaseObserverRegistry() = default;
  ~HwVideoReleaseObserverRegistry() = default;

  base::RepeatingClosure subscriber_;
  SEQUENCE_CHECKER(sequence_checker_);
};

}  // namespace viz

#endif  // ARKWEB_CHROMIUM_EXT_COMPONENTS_VIZ_HOST_HW_VIDEO_RELEASE_OBSERVER_H_
