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

#include "chrome/browser/extensions/api/hwext_actor/json_action_converter.h"

#include "base/functional/bind.h"
#include <type_traits>
#include "chrome/browser/actor/actor_keyed_service.h"
#include "chrome/browser/actor/shared_types.h"
#include "chrome/browser/actor/tools/click_tool_request.h"
#include "chrome/common/actor.mojom.h"
#include "chrome/common/actor/action_result.h"
#include "arkweb/chromium_ext/chrome/browser/actor/arkweb_actor_tab_registry.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "components/sessions/content/session_tab_helper.h"
#include "content/public/browser/web_contents.h"
#include "components/tabs/public/tab_handle_factory.h"
#include "content/public/browser/browser_context.h"

namespace extensions {

namespace {

tabs::TabHandle ConvertSessionTabIdToTabHandle(
    int tab_id,
    content::BrowserContext* browser_context) {
  content::WebContents* web_contents = nullptr;
  bool found = extensions::ExtensionTabUtil::GetTabById(
      tab_id, browser_context,
      /*include_incognito=*/false, &web_contents);
  if (!found || !web_contents) {
    return tabs::TabHandle();
  }
  tabs::TabInterface* tab =
      tabs::TabInterface::MaybeGetFromContents(web_contents);
  if (!tab) {
    // Alloy embedded browsers have no TabStrip; tabs created via
    // chrome.windows.create get their tabId from SessionTabHelper and never
    // hit ExtensionSetTabId. Register an ArkWebActorTab (TabInterface impl)
    // on demand so actor handle resolution works for both paths.
    arkweb::ArkWebActorTabRegistry::GetInstance().SetTabId(web_contents,
                                                           tab_id);
    int32_t handle_value =
        tabs::SessionMappedTabHandleFactory::GetInstance()
            .GetHandleForSessionId(tab_id);
    if (handle_value == tabs::TabHandle::Null().raw_value()) {
      LOG(WARNING) << "[HwextActorTab] tab_id=" << tab_id
                   << " registry SetTabId produced no session handle";
      return tabs::TabHandle();
    }
    return tabs::TabHandle(handle_value);
  }
  return tab->GetHandle();
}

// Returns true if the TabHandle refers to a valid (non-null) tab.
bool IsValidTabHandle(const tabs::TabHandle& handle) {
  return handle.raw_value() != tabs::TabHandle::Null().raw_value();
}

}  // namespace

std::optional<actor::PageTarget> ConvertActorTargetToPageTarget(
    const api::hwext_actor::ActorTarget& target) {
  // spec_lite: ActorTarget is a discriminated union on |kind|.
  // kind="node" requires documentId + nodeId.
  // kind="coordinate" requires x + y + documentId, and coordinateSpace must
  // be "viewportDips" (the only supported space).
  if (target.kind == api::hwext_actor::ActorTargetKind::kNode) {
    if (!target.node_id) {
      return std::nullopt;
    }
    return actor::PageTarget(
        actor::DomNode(*target.node_id, target.document_id));
  } else if (target.kind == api::hwext_actor::ActorTargetKind::kCoordinate) {
    if (!target.x || !target.y) {
      return std::nullopt;
    }
    // spec_lite: coordinateSpace is required for coordinate targets and
    // viewportDips is the only supported space.
    if (target.coordinate_space !=
        api::hwext_actor::CoordinateSpace::kViewportDips) {
      return std::nullopt;
    }
    // spec_lite: x/y are doubles but PageTarget uses integer pixels;
    // reject coordinates that would be silently truncated.
    if (*target.x != static_cast<int>(*target.x) ||
        *target.y != static_cast<int>(*target.y)) {
      return std::nullopt;
    }
    return actor::PageTarget(gfx::Point(static_cast<int>(*target.x),
                                         static_cast<int>(*target.y)));
  }
  // Unknown kind value.
  return std::nullopt;
}

std::unique_ptr<actor::ToolRequest> ConvertJsonActionToToolRequest(
    const api::hwext_actor::ActorAction& action,
    content::BrowserContext* browser_context,
    std::string& error_message) {
  // Field-name discrimination, per the requester's WebIDL: exactly one
  // payload member is present (validated in Run()); dispatch on it.
  if (action.click) {
    const auto& a = *action.click;
    auto tab_handle =
        ConvertSessionTabIdToTabHandle(a.tab_id, browser_context);
    if (!IsValidTabHandle(tab_handle)) {
      error_message = "click action: invalid tabId (no matching tab)";
      return nullptr;
    }
    auto page_target = ConvertActorTargetToPageTarget(a.target);
    if (!page_target) {
      error_message = "click action: invalid target";
      return nullptr;
    }

    using ClickType = actor::mojom::ClickAction_Type;
    using ClickCount = actor::mojom::ClickAction_Count;
    ClickType click_type = ClickType::kLeft;
    if (a.button == api::hwext_actor::MouseButton::kRight) {
      click_type = ClickType::kRight;
    }
    ClickCount click_count = ClickCount::kSingle;
    if (a.count) {
      // Mapping constraint of the internal ClickAction_Count enum
      // (kSingle/kDouble), not a spec_lite clause: the spec only says
      // count defaults to 1. Values other than 1/2 have no downstream
      // click semantic, so they are rejected as invalidArgument.
      if (*a.count == 2) {
        click_count = ClickCount::kDouble;
      } else if (*a.count != 1) {
        error_message = "click action: count must be 1 or 2";
        return nullptr;
      }
    }

    return std::make_unique<actor::ClickToolRequest>(
        tab_handle, std::move(*page_target), click_type, click_count);
  }

  error_message = "no action payload present";
  return nullptr;
}

JsonConversionResult ConvertJsonActionsToToolRequests(
    const std::vector<api::hwext_actor::ActorAction>& actions,
    content::BrowserContext* browser_context) {
  actor::ToolRequestList result;
  std::string error_message;

  for (size_t i = 0; i < actions.size(); ++i) {
    auto tool_request = ConvertJsonActionToToolRequest(
        actions[i], browser_context, error_message);
    if (!tool_request) {
      return base::unexpected(
          ConversionError{i, error_message.empty()
                                 ? "unknown conversion error"
                                 : error_message});
    }
    result.push_back(std::move(tool_request));
  }

  return result;
}

api::hwext_actor::ActorActionStatus ActionResultCodeToActionStatus(
    actor::mojom::ActionResultCode code) {
  using Code = actor::mojom::ActionResultCode;
  using Status = api::hwext_actor::ActorActionStatus;
  switch (code) {
    case Code::kOk:
      return Status::kSuccess;
    case Code::kArgumentsInvalid:
    case Code::kEmptyActionSequence:
    case Code::kNavigateInvalidUrl:
    case Code::kSelectInvalidElement:
    case Code::kSelectNoSuchOption:
    case Code::kTypeTargetNotElement:
    case Code::kTypeUnsupportedCharacters:
    case Code::kTypeInvalidTextEncoding:
    case Code::kLoginNotLoginPage:
    case Code::kLoginNoFillableFields:
    case Code::kMediaControlNoMedia:
      return Status::kInvalidArgument;
    case Code::kTabWentAway:
    case Code::kWindowWentAway:
      return Status::kTabUnavailable;
    case Code::kUrlBlocked:
      return Status::kPermissionDenied;
    case Code::kCrossOriginNavigation:
      return Status::kPermissionDenied;
    case Code::kInvalidDomNodeId:
      return Status::kTargetNotFound;
    case Code::kElementDisabled:
    case Code::kSelectOptionDisabled:
    case Code::kTypeTargetNotFocusable:
      return Status::kFailed;
    case Code::kElementOffscreen:
    case Code::kDragAndReleaseFromOffscreen:
    case Code::kDragAndReleaseToOffscreen:
      return Status::kTargetNotFound;
    case Code::kCoordinatesOutOfBounds:
      return Status::kTargetNotFound;
    case Code::kToolTimeout:
      return Status::kActionTimedOut;
    case Code::kNotImplemented:
    case Code::kToolUnknown:
      return Status::kUnsupportedAction;
    case Code::kObservedTargetElementChanged:
    case Code::kObservedTargetElementDestroyed:
    case Code::kFrameLocationChangedSinceObservation:
    case Code::kHistoryNavigationEntryChanged:
    case Code::kLoginPageChangedDuringSelection:
    case Code::kFormFillingFieldNotFound:
      return Status::kStaleDocument;
    default:
      return Status::kFailed;
  }
}

api::hwext_actor::PerformActionsStatus ActionResultCodeToPerformActionsStatus(
    actor::mojom::ActionResultCode result_code,
    std::optional<size_t> index_of_failed_action) {
  using Code = actor::mojom::ActionResultCode;
  using Status = api::hwext_actor::PerformActionsStatus;
  if (result_code == Code::kOk) {
    return Status::kSuccess;
  }
  if (result_code == Code::kInvokeCanceled || result_code == Code::kTaskPaused ||
      result_code == Code::kTaskWentAway) {
    return Status::kCancelled;
  }
  if (index_of_failed_action.has_value() && *index_of_failed_action > 0) {
    return Status::kPartiallyCompleted;
  }
  return Status::kFailed;
}

}  // namespace extensions
