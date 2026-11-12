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

#include "arkweb/chromium_ext/chrome/browser/devtools/protocol/browser_handler_ohos.h"

#include "arkweb/build/features/features.h"

#if BUILDFLAG(ARKWEB_DEVTOOLS)

#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/web_contents.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "arkweb/chromium_ext/base/ohos/sys_info_utils_ext.h"
#include "arkweb/ohos_nweb/src/cef_delegate/nweb_handler_delegate.h"
#include "base/logging.h"

using protocol::Response;

namespace ohos {

namespace {
bool IsPcLikeDevice() {
  return base::ohos::IsPcDevice() || base::ohos::IsTabletDevice();
}

std::string NormalizeWindowState(const std::string& state) {
  if (state == "minimized" || state == "maximized" ||
      state == "fullscreen" || state == "normal") {
    return state;
  }
  return "normal";
}

// These commands carry only a |window_id| (no target id), so search all hosts
// for the matching window.
OHOS::NWeb::NWebHandlerDelegate* FindDelegateByWindowId(int window_id) {
  OHOS::NWeb::NWebHandlerDelegate* fallback = nullptr;
  for (const auto& host : content::DevToolsAgentHost::GetAll()) {
    content::WebContents* web_contents = host->GetWebContents();
    if (!web_contents) {
      continue;
    }
    auto cef_browser = CefBrowserHostBase::GetBrowserForContents(web_contents);
    if (!cef_browser) {
      continue;
    }
    auto client = cef_browser->GetClient();
    if (!client) {
      continue;
    }
    auto* delegate = static_cast<OHOS::NWeb::NWebHandlerDelegate*>(
        client->AsArkWebClient().get());
    if (!delegate || static_cast<int>(delegate->GetWindowId()) != window_id) {
      continue;
    }
    if (delegate->GetNWebHandler()) {
      return delegate;
    }
    if (!fallback) {
      fallback = delegate;
    }
  }
  return fallback;
}

std::unique_ptr<protocol::Browser::Bounds> BuildBoundsFromDelegate(
    OHOS::NWeb::NWebHandlerDelegate* delegate) {
  int32_t x = 0;
  int32_t y = 0;
  uint32_t w = 0;
  uint32_t h = 0;
  std::string state = "normal";
  auto handler = delegate->GetNWebHandler();
  if (handler && handler->OnGetWindowBounds(x, y, w, h, state)) {
    return protocol::Browser::Bounds::Create()
        .SetLeft(x)
        .SetTop(y)
        .SetWidth(static_cast<int>(w))
        .SetHeight(static_cast<int>(h))
        .SetWindowState(NormalizeWindowState(state))
        .Build();
  }
  LOG(ERROR) << "OnGetWindowBounds failed, handler="
             << (handler ? "set" : "null");
  return protocol::Browser::Bounds::Create()
      .SetLeft(0)
      .SetTop(0)
      .SetWidth(0)
      .SetHeight(0)
      .SetWindowState("normal")
      .Build();
}
}  // namespace

BrowserHandlerOhos::BrowserHandlerOhos(protocol::UberDispatcher* dispatcher,
                                       const std::string& target_id)
    : BrowserHandler(dispatcher, target_id), target_id_(target_id) {}

BrowserHandlerOhos::~BrowserHandlerOhos() = default;

Response BrowserHandlerOhos::GetWindowForTarget(
    std::optional<std::string> target_id,
    int* out_window_id,
    std::unique_ptr<protocol::Browser::Bounds>* out_bounds) {
  const std::string tid = target_id.value_or(target_id_);
  auto host = content::DevToolsAgentHost::GetForId(tid);
  if (!host) {
    return Response::ServerError("No target with given id");
  }
  content::WebContents* web_contents = host->GetWebContents();
  if (!web_contents) {
    return Response::ServerError("No web contents in the target");
  }
  auto cef_browser = CefBrowserHostBase::GetBrowserForContents(web_contents);
  if (!cef_browser) {
    return Response::ServerError("ArkWeb browser not found for target");
  }
  auto client = cef_browser->GetClient();
  if (!client) {
    return Response::ServerError("CEF client not found");
  }
  auto* delegate =
      static_cast<OHOS::NWeb::NWebHandlerDelegate*>(client->AsArkWebClient().get());
  if (!delegate) {
    return Response::ServerError("NWebHandlerDelegate not found");
  }

  *out_window_id = static_cast<int>(delegate->GetWindowId());
  *out_bounds = BuildBoundsFromDelegate(delegate);
  return Response::Success();
}

Response BrowserHandlerOhos::GetWindowBounds(
    int window_id,
    std::unique_ptr<protocol::Browser::Bounds>* out_bounds) {
  auto* delegate = FindDelegateByWindowId(window_id);
  if (!delegate) {
    return Response::ServerError("Browser window not found");
  }
  *out_bounds = BuildBoundsFromDelegate(delegate);
  return Response::Success();
}

Response BrowserHandlerOhos::SetWindowBounds(
    int window_id,
    std::unique_ptr<protocol::Browser::Bounds> window_bounds) {
  auto* delegate = FindDelegateByWindowId(window_id);
  if (!delegate) {
    return Response::ServerError("Browser window not found");
  }

  std::string state = NormalizeWindowState(window_bounds->GetWindowState("normal"));

  const bool has_left = window_bounds->HasLeft();
  const bool has_top = window_bounds->HasTop();
  const bool has_width = window_bounds->HasWidth();
  const bool has_height = window_bounds->HasHeight();
  const bool has_any = has_left || has_top || has_width || has_height;
  const bool has_all = has_left && has_top && has_width && has_height;
  const bool has_state = window_bounds->HasWindowState();

  if (!has_any && !has_state) {
    return Response::InvalidParams(
        "Failed to deserialize params.bounds - BINDINGS: mandatory field "
        "missing at position 22");
  }
  if (has_any && state != "normal") {
    return Response::InvalidParams(
        "The 'minimized', 'maximized' and 'fullscreen' states cannot be "
        "combined with 'left', 'top', 'width' or 'height'");
  }

  // Phone windows are fixed fullscreen; nothing to set.
  if (!IsPcLikeDevice()) {
    return Response::Success();
  }

  auto handler = delegate->GetNWebHandler();
  if (!handler) {
    return Response::ServerError("NWeb handler not found");
  }
  int32_t x = window_bounds->GetLeft(0);
  int32_t y = window_bounds->GetTop(0);
  uint32_t w = static_cast<uint32_t>(window_bounds->GetWidth(0));
  uint32_t h = static_cast<uint32_t>(window_bounds->GetHeight(0));
  if (!has_all && state == "normal") {
    // Fill omitted fields (bounds and/or state) with the current window
    // values, so a state-only request does not zero out the geometry.
    int32_t cur_x = 0;
    int32_t cur_y = 0;
    uint32_t cur_w = 0;
    uint32_t cur_h = 0;
    std::string cur_state = "normal";
    if (!handler->OnGetWindowBounds(cur_x, cur_y, cur_w, cur_h, cur_state)) {
      return Response::ServerError("Failed to get current window bounds");
    }
    x = has_left ? x : cur_x;
    y = has_top ? y : cur_y;
    w = has_width ? w : cur_w;
    h = has_height ? h : cur_h;
  }

  if (!handler->OnSetWindowBounds(x, y, w, h, state)) {
    return Response::ServerError("Failed to set window bounds");
  }
  return Response::Success();
}

}  // namespace ohos

#endif  // BUILDFLAG(ARKWEB_DEVTOOLS)
