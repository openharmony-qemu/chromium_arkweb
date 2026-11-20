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

#ifndef ARKWEB_NAVIGATION_THROTTLE_H_
#define ARKWEB_NAVIGATION_THROTTLE_H_

#include <cstdint>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/web_contents.h"
#include "navigation_throttle_glue.h"

namespace arkweb {

// NavigationThrottle that forwards the four interception stages to the
// application-registered handler through NavigationThrottleGlue. One instance
// is created per navigation when a handler is registered; when no dispatcher
// exists for the WebContents, the factory skips creation entirely
// (zero-overhead opt-out).
class ArkWebNavigationThrottle : public content::NavigationThrottle {
 public:
  // Returns true and adds nothing when no dispatcher is registered for the
  // navigation's WebContents (hot-path short-circuit).
  static void MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry);

  explicit ArkWebNavigationThrottle(
      content::NavigationThrottleRegistry& registry);

  ArkWebNavigationThrottle(const ArkWebNavigationThrottle&) = delete;
  ArkWebNavigationThrottle& operator=(const ArkWebNavigationThrottle&) = delete;

  ~ArkWebNavigationThrottle() override;

  content::NavigationThrottle::ThrottleCheckResult WillStartRequest() override;
  content::NavigationThrottle::ThrottleCheckResult WillRedirectRequest()
      override;
  content::NavigationThrottle::ThrottleCheckResult WillProcessResponse()
      override;
  content::NavigationThrottle::ThrottleCheckResult WillFailRequest() override;

  // Resumes or cancels a deferred navigation. Only the first call takes
  // effect; must be called on the UI thread.
  void ResumeFromDefer();
  void CancelFromDefer();

  const char* GetNameForLogging() override;

 private:
  content::NavigationThrottle::ThrottleCheckResult Dispatch(
      ThrottleStage stage, ThrottleInfo& info);

  raw_ptr<content::WebContents> web_contents_ = nullptr;
  bool is_deferred_ = false;
  bool defer_resolved_ = false;
  scoped_refptr<base::SequencedTaskRunner> ui_task_runner_;

  base::WeakPtrFactory<ArkWebNavigationThrottle> weak_ptr_factory_{this};
};

}  // namespace arkweb

#endif  // ARKWEB_NAVIGATION_THROTTLE_H_
