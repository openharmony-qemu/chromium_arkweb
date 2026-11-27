// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#ifndef ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_ACTOR_ARKWEB_ACTOR_TAB_REGISTRY_H_
#define ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_ACTOR_ARKWEB_ACTOR_TAB_REGISTRY_H_

#include <map>
#include <memory>

#include "base/no_destructor.h"
#include "base/sequence_checker.h"

namespace content {
class WebContents;
}

namespace arkweb {

class ArkWebActorTab;

// Tracks the ArkWeb tabs that are exposed to the Chromium actor engine as
// tabs::TabInterface instances. The CEF browser host registers a tab when
// web_webview assigns it an extension tab id, keying on the WebContents. Each
// registered tab holds a session id equal to that extension tab id, so
// tabs::SessionMappedTabHandleFactory can resolve the tab id used by the actor
// JS API to a tab handle.
class ArkWebActorTabRegistry {
 public:
  static ArkWebActorTabRegistry& GetInstance();

  ArkWebActorTabRegistry(const ArkWebActorTabRegistry&) = delete;
  ArkWebActorTabRegistry& operator=(const ArkWebActorTabRegistry&) = delete;

  // Associates `web_contents` with the extension tab id assigned by
  // web_webview. Creates an ArkWebActorTab on first registration and updates
  // the session id on subsequent calls. No-op when `web_contents` is null or
  // `tab_id` is not a valid extension tab id.
  void SetTabId(content::WebContents* web_contents, int32_t tab_id);

  // Called when a registered WebContents is destroyed. Removes the tab, which
  // in turn frees its tab handle and session mapping.
  void OnWebContentsDestroyed(content::WebContents* web_contents);

 private:
  friend class base::NoDestructor<ArkWebActorTabRegistry>;
  ArkWebActorTabRegistry();
  ~ArkWebActorTabRegistry();

  // The keys outlive the values: WebContents are removed by
  // OnWebContentsDestroyed before their destruction completes.
  std::map<content::WebContents*, std::unique_ptr<ArkWebActorTab>> tabs_;

  SEQUENCE_CHECKER(sequence_checker_);
};

}  // namespace arkweb

#endif  // ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_ACTOR_ARKWEB_ACTOR_TAB_REGISTRY_H_
