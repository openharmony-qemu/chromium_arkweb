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

#ifndef ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_ACTOR_ARKWEB_ACTOR_TAB_H_
#define ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_ACTOR_ARKWEB_ACTOR_TAB_H_

#include <memory>
#include <optional>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/types/pass_key.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tabs/public/split_tab_id.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents_observer.h"
#include "ui/base/unowned_user_data/unowned_user_data_host.h"

namespace content {
class WebContents;
}

namespace actor {
class ActorTabData;
}

namespace arkweb {

class ArkWebActorTabRegistry;

// Adapts a web_webview-owned WebContents to the tabs::TabInterface abstraction
// so that the Chromium actor engine can resolve tab handles to a real tab. The
// session id of the tab is the extension tab id assigned by web_webview, which
// makes tabs::SessionMappedTabHandleFactory map between extension tab ids and
// tab handles.
class ArkWebActorTab : public tabs::TabInterface {
 public:
  ArkWebActorTab(content::WebContents* web_contents,
                 int32_t session_id,
                 ArkWebActorTabRegistry* registry);
  ~ArkWebActorTab() override;

  ArkWebActorTab(const ArkWebActorTab&) = delete;
  ArkWebActorTab& operator=(const ArkWebActorTab&) = delete;

  // Re-associates this tab with a new session id (extension tab id). The tab
  // keeps its handle value, only the session mapping is updated.
  void UpdateSessionId(int32_t session_id);

  base::WeakPtr<tabs::TabInterface> GetWeakPtr() override;
  content::WebContents* GetContents() const override;
  void Close() override;
  base::CallbackListSubscription RegisterWillDiscardContents(
      tabs::TabInterface::WillDiscardContentsCallback callback) override;
  bool IsActivated() const override;
  base::CallbackListSubscription RegisterDidActivate(
      tabs::TabInterface::DidActivateCallback callback) override;
  base::CallbackListSubscription RegisterWillDeactivate(
      tabs::TabInterface::WillDeactivateCallback callback) override;
  bool IsVisible() const override;
  bool IsSelected() const override;
  base::CallbackListSubscription RegisterDidBecomeVisible(
      tabs::TabInterface::DidBecomeVisibleCallback callback) override;
  base::CallbackListSubscription RegisterWillBecomeHidden(
      tabs::TabInterface::WillBecomeHiddenCallback callback) override;
  base::CallbackListSubscription RegisterWillDetach(
      tabs::TabInterface::WillDetach callback) override;
  base::CallbackListSubscription RegisterDidInsert(
      tabs::TabInterface::DidInsertCallback callback) override;
  base::CallbackListSubscription RegisterPinnedStateChanged(
      tabs::TabInterface::PinnedStateChangedCallback callback) override;
  base::CallbackListSubscription RegisterGroupChanged(
      tabs::TabInterface::GroupChangedCallback callback) override;
  bool CanShowModalUI() const override;
  std::unique_ptr<tabs::ScopedTabModalUI> ShowModalUI() override;
  base::CallbackListSubscription RegisterModalUIChanged(
      tabs::TabInterface::TabInterfaceCallback callback) override;
  bool IsInNormalWindow() const override;
  BrowserWindowInterface* GetBrowserWindowInterface() override;
  const BrowserWindowInterface* GetBrowserWindowInterface() const override;
  tabs::TabFeatures* GetTabFeatures() override;
  const tabs::TabFeatures* GetTabFeatures() const override;
  bool IsPinned() const override;
  bool IsSplit() const override;
  std::optional<tab_groups::TabGroupId> GetGroup() const override;
  std::optional<split_tabs::SplitTabId> GetSplit() const override;
  tabs::TabCollection* GetParentCollection(
      base::PassKey<tabs::TabCollection>) const override;
  const tabs::TabCollection* GetParentCollection() const override;
  void OnReparented(tabs::TabCollection* parent,
                    base::PassKey<tabs::TabCollection>) override;
  void OnAncestorChanged(base::PassKey<tabs::TabCollection>) override;
  ui::UnownedUserDataHost& GetUnownedUserDataHost() override;
  const ui::UnownedUserDataHost& GetUnownedUserDataHost() const override;

 private:
  // Erases the tab from the registry when the wrapped WebContents is destroyed.
  // Removing the currently-notified observer from a base::ObserverList is safe;
  // removal is deferred until iteration finishes.
  class Observer : public content::WebContentsObserver {
   public:
    Observer(content::WebContents* web_contents,
             ArkWebActorTabRegistry* registry);
    void WebContentsDestroyed() override;

   private:
    raw_ptr<ArkWebActorTabRegistry> registry_;
  };

  raw_ptr<content::WebContents> web_contents_;
  raw_ptr<ArkWebActorTabRegistry> registry_;
  Observer observer_;

  base::RepeatingCallbackList<void(tabs::TabInterface*)> did_activate_callbacks_;
  base::RepeatingCallbackList<void(tabs::TabInterface*)> will_deactivate_callbacks_;
  base::RepeatingCallbackList<void(tabs::TabInterface*)>
      did_become_visible_callbacks_;
  base::RepeatingCallbackList<void(tabs::TabInterface*)> will_become_hidden_callbacks_;
  base::RepeatingCallbackList<void(tabs::TabInterface*)> did_insert_callbacks_;
  base::RepeatingCallbackList<void(tabs::TabInterface*)> modal_ui_changed_callbacks_;
  base::RepeatingCallbackList<void(tabs::TabInterface*, bool)>
      pinned_state_changed_callbacks_;
  base::RepeatingCallbackList<void(tabs::TabInterface*, std::optional<tab_groups::TabGroupId>)>
      group_changed_callbacks_;
  base::RepeatingCallbackList<void(tabs::TabInterface*, content::WebContents*,
                                   content::WebContents*)>
      will_discard_contents_callbacks_;
  base::RepeatingCallbackList<void(tabs::TabInterface*, tabs::TabInterface::DetachReason)>
      will_detach_callbacks_;

  ui::UnownedUserDataHost unowned_user_data_host_;
  // Desktop tabs attach actor::ActorTabData via TabFeatures; ArkWebActorTab has
  // no TabFeatures, so it owns the data directly to satisfy
  // ActorKeyedService::RequestTabObservation (which dereferences the result of
  // ActorTabData::From without a null check). Declared after
  // unowned_user_data_host_ so it is destroyed (and unregisters) first.
  std::unique_ptr<actor::ActorTabData> actor_tab_data_;
  base::WeakPtrFactory<ArkWebActorTab> weak_factory_{this};
};

}  // namespace arkweb

#endif  // ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_ACTOR_ARKWEB_ACTOR_TAB_H_
