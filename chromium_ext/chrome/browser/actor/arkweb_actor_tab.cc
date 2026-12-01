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

#include "arkweb/chromium_ext/chrome/browser/actor/arkweb_actor_tab.h"

#include <utility>

#include "arkweb/chromium_ext/chrome/browser/actor/arkweb_actor_tab_registry.h"
#include "chrome/browser/actor/actor_tab_data.h"
#include "content/public/browser/web_contents.h"

namespace arkweb {

ArkWebActorTab::Observer::Observer(content::WebContents* web_contents,
                                   ArkWebActorTabRegistry* registry)
    : content::WebContentsObserver(web_contents), registry_(registry) {}

void ArkWebActorTab::Observer::WebContentsDestroyed() {
  content::WebContents* contents = web_contents();
  registry_->OnWebContentsDestroyed(contents);
  // `this` is owned by the ArkWebActorTab that was just erased from the
  // registry. base::ObserverList defers removal of the currently-notified
  // observer, so destroying this observer mid-notification is safe.
}

ArkWebActorTab::ArkWebActorTab(content::WebContents* web_contents,
                               int32_t session_id,
                               ArkWebActorTabRegistry* registry)
    : web_contents_(web_contents),
      registry_(registry),
      observer_(web_contents, registry) {
  SetSessionId(session_id);
  // Desktop tabs get actor::ActorTabData from TabFeatures, which ArkWebActorTab
  // does not have. Attach it here so RequestTabObservation can cache the
  // observed page content (and TOCTOU validation can read it back).
  actor_tab_data_ = std::make_unique<actor::ActorTabData>(this);
}

ArkWebActorTab::~ArkWebActorTab() = default;

void ArkWebActorTab::UpdateSessionId(int32_t session_id) {
  SetSessionId(session_id);
}

base::WeakPtr<tabs::TabInterface> ArkWebActorTab::GetWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

content::WebContents* ArkWebActorTab::GetContents() const {
  return web_contents_;
}

void ArkWebActorTab::Close() {}

base::CallbackListSubscription
ArkWebActorTab::RegisterWillDiscardContents(
    tabs::TabInterface::WillDiscardContentsCallback callback) {
  return will_discard_contents_callbacks_.Add(std::move(callback));
}

bool ArkWebActorTab::IsActivated() const {
  return false;
}

base::CallbackListSubscription ArkWebActorTab::RegisterDidActivate(
    tabs::TabInterface::DidActivateCallback callback) {
  return did_activate_callbacks_.Add(std::move(callback));
}

base::CallbackListSubscription ArkWebActorTab::RegisterWillDeactivate(
    tabs::TabInterface::WillDeactivateCallback callback) {
  return will_deactivate_callbacks_.Add(std::move(callback));
}

bool ArkWebActorTab::IsVisible() const {
  return false;
}

bool ArkWebActorTab::IsSelected() const {
  return false;
}

base::CallbackListSubscription ArkWebActorTab::RegisterDidBecomeVisible(
    tabs::TabInterface::DidBecomeVisibleCallback callback) {
  return did_become_visible_callbacks_.Add(std::move(callback));
}

base::CallbackListSubscription ArkWebActorTab::RegisterWillBecomeHidden(
    tabs::TabInterface::WillBecomeHiddenCallback callback) {
  return will_become_hidden_callbacks_.Add(std::move(callback));
}

base::CallbackListSubscription ArkWebActorTab::RegisterWillDetach(
    tabs::TabInterface::WillDetach callback) {
  return will_detach_callbacks_.Add(std::move(callback));
}

base::CallbackListSubscription ArkWebActorTab::RegisterDidInsert(
    tabs::TabInterface::DidInsertCallback callback) {
  return did_insert_callbacks_.Add(std::move(callback));
}

base::CallbackListSubscription ArkWebActorTab::RegisterPinnedStateChanged(
    tabs::TabInterface::PinnedStateChangedCallback callback) {
  return pinned_state_changed_callbacks_.Add(std::move(callback));
}

base::CallbackListSubscription ArkWebActorTab::RegisterGroupChanged(
    tabs::TabInterface::GroupChangedCallback callback) {
  return group_changed_callbacks_.Add(std::move(callback));
}

bool ArkWebActorTab::CanShowModalUI() const {
  return true;
}

std::unique_ptr<tabs::ScopedTabModalUI> ArkWebActorTab::ShowModalUI() {
  return std::make_unique<tabs::ScopedTabModalUI>();
}

base::CallbackListSubscription ArkWebActorTab::RegisterModalUIChanged(
    tabs::TabInterface::TabInterfaceCallback callback) {
  return modal_ui_changed_callbacks_.Add(std::move(callback));
}

bool ArkWebActorTab::IsInNormalWindow() const {
  return false;
}

BrowserWindowInterface* ArkWebActorTab::GetBrowserWindowInterface() {
  return nullptr;
}

const BrowserWindowInterface* ArkWebActorTab::GetBrowserWindowInterface() const {
  return nullptr;
}

tabs::TabFeatures* ArkWebActorTab::GetTabFeatures() {
  return nullptr;
}

const tabs::TabFeatures* ArkWebActorTab::GetTabFeatures() const {
  return nullptr;
}

bool ArkWebActorTab::IsPinned() const {
  return false;
}

bool ArkWebActorTab::IsSplit() const {
  return false;
}

std::optional<tab_groups::TabGroupId> ArkWebActorTab::GetGroup() const {
  return std::nullopt;
}

std::optional<split_tabs::SplitTabId> ArkWebActorTab::GetSplit() const {
  return std::nullopt;
}

tabs::TabCollection* ArkWebActorTab::GetParentCollection(
    base::PassKey<tabs::TabCollection>) const {
  return nullptr;
}

const tabs::TabCollection* ArkWebActorTab::GetParentCollection() const {
  return nullptr;
}

void ArkWebActorTab::OnReparented(tabs::TabCollection* parent,
                                  base::PassKey<tabs::TabCollection>) {}

void ArkWebActorTab::OnAncestorChanged(base::PassKey<tabs::TabCollection>) {}

ui::UnownedUserDataHost& ArkWebActorTab::GetUnownedUserDataHost() {
  return unowned_user_data_host_;
}

const ui::UnownedUserDataHost& ArkWebActorTab::GetUnownedUserDataHost() const {
  return unowned_user_data_host_;
}

}  // namespace arkweb
