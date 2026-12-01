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

#ifndef CHROME_BROWSER_EXTENSIONS_API_HWEXT_ACTOR_JSON_ACTION_CONVERTER_H_
#define CHROME_BROWSER_EXTENSIONS_API_HWEXT_ACTOR_JSON_ACTION_CONVERTER_H_

#include <optional>
#include <string>
#include <vector>

#include "base/types/expected.h"
#include "chrome/browser/actor/browser_action_util.h"
#include "chrome/browser/actor/shared_types.h"
#include "arkweb/chromium_ext/chrome/common/extensions/api/hwext_actor.h"

namespace content {
class BrowserContext;
}

namespace extensions {

// Converts an ActorTarget discriminated dictionary to a PageTarget.
// Returns std::nullopt if the target is invalid.
std::optional<actor::PageTarget> ConvertActorTargetToPageTarget(
    const api::hwext_actor::ActorTarget& target);

// Converts a single JSON ActorAction to a ToolRequest.
// Returns nullptr on failure and sets error_message.
std::unique_ptr<actor::ToolRequest> ConvertJsonActionToToolRequest(
    const api::hwext_actor::ActorAction& action,
    content::BrowserContext* browser_context,
    std::string& error_message);

// Details of a failed action conversion: the index of the failing action
// and a human-readable reason.
struct ConversionError {
  size_t index;
  std::string message;
};

// Batch conversion result: the ToolRequestList on success, or a
// ConversionError (index + reason) of the first failing action.
using JsonConversionResult =
    base::expected<actor::ToolRequestList, ConversionError>;

// Batch-converts a vector of ActorActions to a ToolRequestList.
// Returns base::unexpected(ConversionError) if any action fails to convert.
JsonConversionResult ConvertJsonActionsToToolRequests(
    const std::vector<api::hwext_actor::ActorAction>& actions,
    content::BrowserContext* browser_context);

// Maps ActionResultCode to the stable ActorActionStatus string enum.
api::hwext_actor::ActorActionStatus ActionResultCodeToActionStatus(
    actor::mojom::ActionResultCode code);

// Maps ActionResultCode + failure info to the PerformActionsStatus string.
api::hwext_actor::PerformActionsStatus ActionResultCodeToPerformActionsStatus(
    actor::mojom::ActionResultCode result_code,
    std::optional<size_t> index_of_failed_action);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_HWEXT_ACTOR_JSON_ACTION_CONVERTER_H_
