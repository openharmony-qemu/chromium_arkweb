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

#include "arkweb/chromium_ext/content/browser/arkweb_navigation_throttle.h"

#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/logging.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "navigation_throttle_glue.h"
#include "net/base/net_errors.h"
#include "net/http/http_response_headers.h"

namespace arkweb {

namespace {

std::string GetHeaderOrDefault(const net::HttpResponseHeaders* headers,
                               const char* name) {
  if (headers == nullptr) {
    return std::string();
  }
  std::string value;
  if (!headers->EnumerateHeader(nullptr, name, &value)) {
    return std::string();
  }
  return value;
}

}  // namespace

// static
void ArkWebNavigationThrottle::MaybeCreateAndAdd(
    content::NavigationThrottleRegistry& registry) {
  content::WebContents* web_contents =
      registry.GetNavigationHandle().GetWebContents();
  if (web_contents == nullptr) {
    return;
  }
  if (!NavigationThrottleGlue::GetInstance()->HasDispatcher(web_contents)) {
    // No application handler registered: zero-overhead opt-out.
    // No throttle instance is created or registered.
    return;
  }
  registry.AddThrottle(std::make_unique<ArkWebNavigationThrottle>(registry));
}

ArkWebNavigationThrottle::ArkWebNavigationThrottle(
    content::NavigationThrottleRegistry& registry)
    : content::NavigationThrottle(registry),
      web_contents_(registry.GetNavigationHandle().GetWebContents()),
      ui_task_runner_(base::SequencedTaskRunner::GetCurrentDefault()) {}

ArkWebNavigationThrottle::~ArkWebNavigationThrottle() = default;

content::NavigationThrottle::ThrottleCheckResult
ArkWebNavigationThrottle::WillStartRequest() {
  // Local string variables must outlive the Dispatch call: ThrottleInfo keeps
  // const char* views only.
  std::string url = navigation_handle()->GetURL().spec();
  std::string request_method = navigation_handle()->GetRequestMethod();
  ThrottleInfo info;
  info.url = url.c_str();
  info.isMainFrame = navigation_handle()->IsInMainFrame();
  info.hasUserGesture = navigation_handle()->HasUserGesture();
  info.isRendererInitiated = navigation_handle()->IsRendererInitiated();
  info.isRedirect = false;
  info.pageTransition =
      static_cast<int32_t>(navigation_handle()->GetPageTransition());
  info.requestMethod = request_method.c_str();
  return Dispatch(ThrottleStage::WILL_START_REQUEST, info);
}

content::NavigationThrottle::ThrottleCheckResult
ArkWebNavigationThrottle::WillRedirectRequest() {
  std::string url = navigation_handle()->GetURL().spec();
  std::string request_method = navigation_handle()->GetRequestMethod();
  ThrottleInfo info;
  info.url = url.c_str();
  info.isMainFrame = navigation_handle()->IsInMainFrame();
  info.hasUserGesture = navigation_handle()->HasUserGesture();
  info.isRendererInitiated = navigation_handle()->IsRendererInitiated();
  info.isRedirect = navigation_handle()->WasServerRedirect();
  info.pageTransition =
      static_cast<int32_t>(navigation_handle()->GetPageTransition());
  info.requestMethod = request_method.c_str();
  const net::HttpResponseHeaders* headers =
      navigation_handle()->GetResponseHeaders();
  if (headers != nullptr) {
    info.statusCode = headers->response_code();
  }
  return Dispatch(ThrottleStage::WILL_REDIRECT_REQUEST, info);
}

content::NavigationThrottle::ThrottleCheckResult
ArkWebNavigationThrottle::WillProcessResponse() {
  std::string url = navigation_handle()->GetURL().spec();
  std::string request_method = navigation_handle()->GetRequestMethod();
  std::string mime_type;
  std::string content_disposition;
  ThrottleInfo info;
  info.url = url.c_str();
  info.isMainFrame = navigation_handle()->IsInMainFrame();
  info.hasUserGesture = navigation_handle()->HasUserGesture();
  info.isRendererInitiated = navigation_handle()->IsRendererInitiated();
  info.isRedirect = navigation_handle()->WasServerRedirect();
  info.pageTransition =
      static_cast<int32_t>(navigation_handle()->GetPageTransition());
  info.requestMethod = request_method.c_str();
  const net::HttpResponseHeaders* headers =
      navigation_handle()->GetResponseHeaders();
  if (headers != nullptr) {
    info.statusCode = headers->response_code();
    headers->GetMimeType(&mime_type);
    info.mimeType = mime_type.c_str();
    content_disposition =
        GetHeaderOrDefault(headers, "Content-Disposition");
    info.contentDisposition = content_disposition.c_str();
  }
  return Dispatch(ThrottleStage::WILL_PROCESS_RESPONSE, info);
}

content::NavigationThrottle::ThrottleCheckResult
ArkWebNavigationThrottle::WillFailRequest() {
  std::string url = navigation_handle()->GetURL().spec();
  std::string request_method = navigation_handle()->GetRequestMethod();
  std::string error_description =
      net::ErrorToShortString(navigation_handle()->GetNetErrorCode());
  ThrottleInfo info;
  info.url = url.c_str();
  info.isMainFrame = navigation_handle()->IsInMainFrame();
  info.hasUserGesture = navigation_handle()->HasUserGesture();
  info.isRendererInitiated = navigation_handle()->IsRendererInitiated();
  info.isRedirect = navigation_handle()->WasServerRedirect();
  info.pageTransition =
      static_cast<int32_t>(navigation_handle()->GetPageTransition());
  info.requestMethod = request_method.c_str();
  info.errorCode =
      static_cast<int32_t>(navigation_handle()->GetNetErrorCode());
  info.errorDescription = error_description.c_str();
  return Dispatch(ThrottleStage::WILL_FAIL_REQUEST, info);
}

content::NavigationThrottle::ThrottleCheckResult
ArkWebNavigationThrottle::Dispatch(ThrottleStage stage, ThrottleInfo& info) {
  // The defer sink posts back to the UI thread (the thread this method runs
  // on) and re-checks the weak pointer, so a destroyed throttle or
  // WebContents results in a safe no-op.
  ThrottleDeferSink sink = [runner = ui_task_runner_,
                            weak = weak_ptr_factory_.GetWeakPtr()](bool proceed) {
    if (runner == nullptr) {
      return;
    }
    runner->PostTask(
        FROM_HERE, base::BindOnce([](base::WeakPtr<ArkWebNavigationThrottle> weak,
                                     bool proceed) {
          if (!weak) {
            return;
          }
          if (proceed) {
            weak->ResumeFromDefer();
          } else {
            weak->CancelFromDefer();
          }
        }, std::move(weak), proceed));
  };
  ThrottleResult result = NavigationThrottleGlue::GetInstance()->DispatchEvent(
      web_contents_, stage, info, std::move(sink));
  if (!result.dispatched) {
    return content::NavigationThrottle::PROCEED;
  }
  switch (result.action) {
    case arkweb::ThrottleAction::CANCEL:
      return content::NavigationThrottle::CANCEL;
    case arkweb::ThrottleAction::DEFER:
      if (stage == ThrottleStage::WILL_FAIL_REQUEST) {
        // A failed navigation cannot be deferred; DEFER is treated as
        // PROCEED. Log a warning so the application developer can detect
        // the silent downgrade. is_deferred_ is left false so any late
        // sink callback (e.g. JS callback.proceed() that raced with this
        // downgrade) is ignored instead of DCHECK-crashing in
        // NavigationRequest::CancelDeferredNavigation.
        LOG(WARNING) << "ArkWebNavigationThrottle: DEFER returned for "
                     << "WILL_FAIL_REQUEST is downgraded to PROCEED";
        return content::NavigationThrottle::PROCEED;
      }
      is_deferred_ = true;
      defer_resolved_ = false;
      return content::NavigationThrottle::DEFER;
    case arkweb::ThrottleAction::PROCEED:
      break;
  }
  return content::NavigationThrottle::PROCEED;
}

void ArkWebNavigationThrottle::ResumeFromDefer() {
  if (!is_deferred_ || defer_resolved_) {
    // Either the throttle never entered DEFER (e.g. the handler returned
    // PROCEED/CANCEL but a sink callback raced in via PostTask, or the
    // WILL_FAIL_REQUEST downgrade path), or the defer was already
    // resolved. Only a throttle that is currently deferred and unresolved
    // can be resumed.
    return;
  }
  defer_resolved_ = true;
  Resume();
}

void ArkWebNavigationThrottle::CancelFromDefer() {
  if (!is_deferred_ || defer_resolved_) {
    return;
  }
  defer_resolved_ = true;
  CancelDeferredNavigation(content::NavigationThrottle::CANCEL);
}

const char* ArkWebNavigationThrottle::GetNameForLogging() {
  return "ArkWebNavigationThrottle";
}

}  // namespace arkweb
