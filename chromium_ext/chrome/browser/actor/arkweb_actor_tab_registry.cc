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

#include "arkweb/chromium_ext/chrome/browser/actor/arkweb_actor_tab_registry.h"

#include <utility>

#include "arkweb/chromium_ext/chrome/browser/actor/arkweb_actor_tab.h"
#include "content/public/browser/web_contents.h"

namespace arkweb {

ArkWebActorTabRegistry& ArkWebActorTabRegistry::GetInstance() {
  static base::NoDestructor<ArkWebActorTabRegistry> instance;
  return *instance;
}

ArkWebActorTabRegistry::ArkWebActorTabRegistry() = default;

ArkWebActorTabRegistry::~ArkWebActorTabRegistry() = default;

void ArkWebActorTabRegistry::SetTabId(content::WebContents* web_contents,
                                      int32_t tab_id) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (!web_contents || tab_id <= 0) {
    return;
  }

  auto it = tabs_.find(web_contents);
  if (it != tabs_.end()) {
    it->second->UpdateSessionId(tab_id);
    return;
  }

  tabs_[web_contents] =
      std::make_unique<ArkWebActorTab>(web_contents, tab_id, this);
}

void ArkWebActorTabRegistry::OnWebContentsDestroyed(
    content::WebContents* web_contents) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  tabs_.erase(web_contents);
}

}  // namespace arkweb
