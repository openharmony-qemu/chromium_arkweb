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

#ifndef ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_DEVTOOLS_PROTOCOL_BROWSER_HANDLER_OHOS_H_
#define ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_DEVTOOLS_PROTOCOL_BROWSER_HANDLER_OHOS_H_

#include <memory>
#include <optional>
#include <string>

#include "chrome/browser/devtools/protocol/browser_handler.h"

namespace ohos {

class BrowserHandlerOhos : public BrowserHandler {
 public:
  BrowserHandlerOhos(protocol::UberDispatcher* dispatcher,
                     const std::string& target_id);

  BrowserHandlerOhos(const BrowserHandlerOhos&) = delete;
  BrowserHandlerOhos& operator=(const BrowserHandlerOhos&) = delete;

  ~BrowserHandlerOhos() override;

  protocol::Response GetWindowForTarget(
      std::optional<std::string> target_id,
      int* out_window_id,
      std::unique_ptr<protocol::Browser::Bounds>* out_bounds) override;
  protocol::Response GetWindowBounds(
      int window_id,
      std::unique_ptr<protocol::Browser::Bounds>* out_bounds) override;
  protocol::Response SetWindowBounds(
      int window_id,
      std::unique_ptr<protocol::Browser::Bounds> window_bounds) override;

 private:
  std::string target_id_;
};

}  // namespace ohos

#endif  // ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_DEVTOOLS_PROTOCOL_BROWSER_HANDLER_OHOS_H_
