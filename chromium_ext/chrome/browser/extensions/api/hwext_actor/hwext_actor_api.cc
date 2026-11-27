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

#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext_actor/hwext_actor_api.h"

#include <cstdint>
#include <iterator>
#include <optional>
#include <algorithm>
#include <utility>
#include <vector>

#include "arkweb/build/features/features.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/strings/string_number_conversions.h"
#include "base/json/json_writer.h"
#include "third_party/abseil-cpp/absl/strings/str_format.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "base/trace_event/trace_event.h"
#include "base/base64.h"
#include "extensions/common/permissions/permissions_data.h"
#include "chrome/browser/actor/actor_keyed_service.h"
#include "arkweb/chromium_ext/chrome/browser/actor/arkweb_actor_tab_registry.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/actor/actor_task.h"
#include "chrome/browser/actor/actor_task_metadata.h"
#include "chrome/browser/actor/aggregated_journal_in_memory_serializer.h"
#include "chrome/browser/actor/browser_action_util.h"
#include "chrome/common/actor/action_result.h"
#include "chrome/common/actor/journal_details_builder.h"
#include "chrome/common/actor/task_id.h"
#include "chrome/browser/extensions/api/hwext_actor/hwext_actor_owner_registry.h"
#include "chrome/common/actor_webui.mojom.h"
#include "arkweb/chromium_ext/chrome/common/extensions/api/hwext_actor.h"
#include "components/optimization_guide/proto/features/actions_data.pb.h"
#include "chrome/common/extensions/api/tabs.h"
#include "components/optimization_guide/proto/features/model_prototyping.pb.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/tabs/public/tab_handle_factory.h"
#include "components/tabs/public/tab_interface.h"

#include <map>
#include <memory>
#include <set>
#include <string>

#include "chrome/browser/actor/actor_tab_data.h"
#include "chrome/browser/page_content_annotations/multi_source_page_context_fetcher.h"
#include "components/optimization_guide/content/browser/page_content_proto_provider.h"
#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext_actor/json_action_converter.h"
#include "chrome/browser/actor/tools/tool_request.h"
#include "components/optimization_guide/proto/features/common_quality_data.pb.h"

#if BUILDFLAG(IS_ARKWEB)
#include "base/command_line.h"
#include "content/public/common/content_switches.h"
#include "arkweb/chromium_ext/content/public/common/content_switches_ext.h"
#endif

namespace extensions {

namespace {
// Maps the extension API state enum to a string for the generated
// TaskInfo dictionary.
api::hwext_actor::ActorTaskState ActorTaskStateToExtension(
    actor::ActorTask::State state) {
  switch (state) {
    case actor::ActorTask::State::kCreated:
      return api::hwext_actor::ActorTaskState::kCreated;
    case actor::ActorTask::State::kActing:
      return api::hwext_actor::ActorTaskState::kActing;
    case actor::ActorTask::State::kReflecting:
      return api::hwext_actor::ActorTaskState::kReflecting;
    case actor::ActorTask::State::kPausedByActor:
      return api::hwext_actor::ActorTaskState::kPausedByActor;
    case actor::ActorTask::State::kPausedByUser:
      return api::hwext_actor::ActorTaskState::kPausedByUser;
    case actor::ActorTask::State::kCancelled:
      return api::hwext_actor::ActorTaskState::kCancelled;
    case actor::ActorTask::State::kFinished:
      return api::hwext_actor::ActorTaskState::kFinished;
    case actor::ActorTask::State::kWaitingOnUser:
      return api::hwext_actor::ActorTaskState::kWaitingOnUser;
    case actor::ActorTask::State::kFailed:
      return api::hwext_actor::ActorTaskState::kFailed;
  }
}

// Builds a TaskInfo dictionary from an ActorTask.
api::hwext_actor::TaskInfo BuildTaskInfo(const actor::ActorTask& task) {
  api::hwext_actor::TaskInfo info;
  info.task_id = task.id().value();
  info.state = ActorTaskStateToExtension(task.GetState());
  if (!task.title().empty()) {
    info.title = task.title();
  }
  return info;
}

// Maps the extension API stop reason to the internal actor stop reason. The
// numeric values of the two enums intentionally differ, so an explicit switch
// (instead of a static cast) is required.
actor::ActorTask::StoppedReason ConvertStopReason(
    api::hwext_actor::ActorTaskStopReason stop_reason) {
  switch (stop_reason) {
    case api::hwext_actor::ActorTaskStopReason::kNone:
      return actor::ActorTask::StoppedReason::kTaskComplete;
    case api::hwext_actor::ActorTaskStopReason::kTaskComplete:
      return actor::ActorTask::StoppedReason::kTaskComplete;
    case api::hwext_actor::ActorTaskStopReason::kStoppedByUser:
      return actor::ActorTask::StoppedReason::kStoppedByUser;
    case api::hwext_actor::ActorTaskStopReason::kModelError:
      return actor::ActorTask::StoppedReason::kModelError;
    case api::hwext_actor::ActorTaskStopReason::kUserStartedNewChat:
      return actor::ActorTask::StoppedReason::kUserStartedNewChat;
    case api::hwext_actor::ActorTaskStopReason::kUserLoadedPreviousChat:
      return actor::ActorTask::StoppedReason::kUserLoadedPreviousChat;
  }
}

}  // namespace

HwextActorApiFunction::HwextActorApiFunction() = default;
HwextActorApiFunction::~HwextActorApiFunction() = default;

bool HwextActorApiFunction::PreRunValidation(std::string* error) {
  if (!actor::ActorKeyedService::Get(browser_context())) {
    *error = "Incognito profile not supported.";
    return false;
  }
  return true;
}

HwextActorCreateTaskFunction::HwextActorCreateTaskFunction() = default;
HwextActorCreateTaskFunction::~HwextActorCreateTaskFunction() = default;

ExtensionFunction::ResponseAction HwextActorCreateTaskFunction::Run() {
  if (!base::CommandLine::ForCurrentProcess()->HasSwitch(
      switches::kEnableNwebEx)) {
    return RespondNow(Error("Current platform is not browser."));
  }

  TRACE_EVENT0("actor", "actor::createTask");
  auto params = api::hwext_actor::CreateTask::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  actor::webui::mojom::TaskOptionsPtr options =
      actor::webui::mojom::TaskOptions::New();
  if (params->task_options && params->task_options->title) {
    options->title = *params->task_options->title;
  }

  auto* actor_service = actor::ActorKeyedService::Get(browser_context());
  if (!actor_service) {
    return RespondNow(Error("Incognito profile not supported."));
  }

  // Enforce per-extension task limit.
  auto* registry = HwextActorOwnerRegistry::Get(browser_context());
  if (!registry) {
    return RespondNow(Error("Task registry unavailable."));
  }
  size_t count = registry->GetTaskCountForOwner(extension_id());
  if (count >= HwextActorOwnerRegistry::kMaxTasksPerExtension) {
    LOG(WARNING) << "createTask: extension " << extension_id()
                 << " already has " << count << " tasks (max "
                 << HwextActorOwnerRegistry::kMaxTasksPerExtension << ")";
    return RespondNow(Error(
        "Maximum number of concurrent tasks (" +
        base::NumberToString(
            HwextActorOwnerRegistry::kMaxTasksPerExtension) +
        ") reached for this extension."));
  }

  actor::TaskId task_id = actor_service->CreateTaskWithOptions(
      std::move(options), /*delegate=*/nullptr);

  if (task_id.is_null()) {
    return RespondNow(Error("Actor task system unavailable."));
  }

  // Register TaskId -> ExtensionId mapping for owner-level isolation.
  registry->Register(task_id, extension_id());

  return RespondNow(ArgumentList(
      api::hwext_actor::CreateTask::Results::Create(task_id.value())));
}

HwextActorStopTaskFunction::HwextActorStopTaskFunction() = default;
HwextActorStopTaskFunction::~HwextActorStopTaskFunction() = default;

ExtensionFunction::ResponseAction HwextActorStopTaskFunction::Run() {
  if (!base::CommandLine::ForCurrentProcess()->HasSwitch(
      switches::kEnableNwebEx)) {
    return RespondNow(Error("Current platform is not browser."));
  }

  TRACE_EVENT0("actor", "actor::stopTask");
  auto params = api::hwext_actor::StopTask::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  auto* actor_service = actor::ActorKeyedService::Get(browser_context());
  if (!actor_service) {
    return RespondNow(Error("Incognito profile not supported."));
  }

  // Owner-level isolation: only the extension that created the task may stop it.
  actor::TaskId task_id(params->task_id);
  auto* registry = HwextActorOwnerRegistry::Get(browser_context());
  if (!registry || !registry->CheckOwnership(task_id, extension_id())) {
    return RespondNow(Error("Permission denied: not the task owner."));
  }

  actor::ActorTask::StoppedReason reason = ConvertStopReason(params->stop_reason);
  LOG(INFO) << "[ActorTool]: stopTask: calling StopTask, taskId="
            << params->task_id
            << ", internal_reason=" << static_cast<int>(reason);
  actor_service->StopTask(task_id, reason);

  // Ownership mapping cleanup is deferred to HwextActorEventRouter::DispatchTaskRemoved(),
  // which fires when the terminal state notification arrives. Removing here would race
  // with the async state-change callback, causing OnTaskStateChanged/OnTaskRemoved events
  // to be silently dropped (GetOwner returns empty after Remove).
  return RespondNow(
      ArgumentList(api::hwext_actor::StopTask::Results::Create()));
}

// FR-3: pauseTask
HwextActorPauseTaskFunction::HwextActorPauseTaskFunction() = default;
HwextActorPauseTaskFunction::~HwextActorPauseTaskFunction() = default;

ExtensionFunction::ResponseAction HwextActorPauseTaskFunction::Run() {
  if (!base::CommandLine::ForCurrentProcess()->HasSwitch(
      switches::kEnableNwebEx)) {
    return RespondNow(Error("Current platform is not browser."));
  }

  TRACE_EVENT0("actor", "actor::pauseTask");
  auto params = api::hwext_actor::PauseTask::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  auto* actor_service = actor::ActorKeyedService::Get(browser_context());
  if (!actor_service) {
    return RespondNow(Error("Incognito profile not supported."));
  }

  actor::TaskId task_id(params->task_id);

  // Owner-level isolation: only the extension that created the task may pause it.
  auto* registry = HwextActorOwnerRegistry::Get(browser_context());
  if (!registry || !registry->CheckOwnership(task_id, extension_id())) {
    return RespondNow(Error("Permission denied: not the task owner."));
  }

  actor::ActorTask* task = actor_service->GetTask(task_id);
  if (!task) {
    return RespondNow(Error(
        absl::StrFormat("Task %d not found.", params->task_id)));
  }

  bool from_actor = params->pause_reason ==
                        api::hwext_actor::ActorTaskPauseReason::kByActor ||
                    params->pause_reason ==
                        api::hwext_actor::ActorTaskPauseReason::kNone;
  task->Pause(from_actor);

  return RespondNow(
      ArgumentList(api::hwext_actor::PauseTask::Results::Create()));
}

// FR-4: resumeTask
HwextActorResumeTaskFunction::HwextActorResumeTaskFunction() = default;
HwextActorResumeTaskFunction::~HwextActorResumeTaskFunction() = default;

ExtensionFunction::ResponseAction HwextActorResumeTaskFunction::Run() {
  if (!base::CommandLine::ForCurrentProcess()->HasSwitch(
      switches::kEnableNwebEx)) {
    return RespondNow(Error("Current platform is not browser."));
  }

  TRACE_EVENT0("actor", "actor::resumeTask");
  auto params = api::hwext_actor::ResumeTask::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  auto* actor_service = actor::ActorKeyedService::Get(browser_context());
  if (!actor_service) {
    return RespondNow(Error("Incognito profile not supported."));
  }

  actor::TaskId task_id(params->task_id);

  // Owner-level isolation: only the extension that created the task may resume it.
  auto* registry = HwextActorOwnerRegistry::Get(browser_context());
  if (!registry || !registry->CheckOwnership(task_id, extension_id())) {
    return RespondNow(Error("Permission denied: not the task owner."));
  }

  actor::ActorTask* task = actor_service->GetTask(task_id);
  if (!task) {
    return RespondNow(Error(
        absl::StrFormat("Task %d not found.", params->task_id)));
  }

  task->Resume();

  return RespondNow(
      ArgumentList(api::hwext_actor::ResumeTask::Results::Create()));
}

// FR-5: getTaskState
HwextActorGetTaskStateFunction::HwextActorGetTaskStateFunction() = default;
HwextActorGetTaskStateFunction::~HwextActorGetTaskStateFunction() = default;

ExtensionFunction::ResponseAction HwextActorGetTaskStateFunction::Run() {
  if (!base::CommandLine::ForCurrentProcess()->HasSwitch(
      switches::kEnableNwebEx)) {
    return RespondNow(Error("Current platform is not browser."));
  }

  TRACE_EVENT0("actor", "actor::getTaskState");
  auto params = api::hwext_actor::GetTaskState::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  auto* actor_service = actor::ActorKeyedService::Get(browser_context());
  if (!actor_service) {
    return RespondNow(Error("Incognito profile not supported."));
  }

  actor::TaskId task_id(params->task_id);

  // Owner-level isolation: only the extension that created the task may query it.
  auto* registry = HwextActorOwnerRegistry::Get(browser_context());
  if (!registry || !registry->CheckOwnership(task_id, extension_id())) {
    return RespondNow(Error("Permission denied: not the task owner."));
  }

  actor::ActorTask* task = actor_service->GetTask(task_id);
  if (!task) {
    return RespondNow(Error(
        absl::StrFormat("Task %d not found.", params->task_id)));
  }

  api::hwext_actor::ActorTaskState state = ActorTaskStateToExtension(task->GetState());
  return RespondNow(ArgumentList(
      api::hwext_actor::GetTaskState::Results::Create(state)));
}

// FR-6: getTasks
HwextActorGetTasksFunction::HwextActorGetTasksFunction() = default;
HwextActorGetTasksFunction::~HwextActorGetTasksFunction() = default;

ExtensionFunction::ResponseAction HwextActorGetTasksFunction::Run() {
  if (!base::CommandLine::ForCurrentProcess()->HasSwitch(
      switches::kEnableNwebEx)) {
    return RespondNow(Error("Current platform is not browser."));
  }

  TRACE_EVENT0("actor", "actor::getTasks");
  auto* actor_service = actor::ActorKeyedService::Get(browser_context());
  if (!actor_service) {
    return RespondNow(Error("Incognito profile not supported."));
  }

  std::vector<api::hwext_actor::TaskInfo> tasks;

  // Owner-level isolation: only return tasks created by this extension.
  auto* registry = HwextActorOwnerRegistry::Get(browser_context());
  if (!registry) {
    return RespondNow(ArgumentList(
        api::hwext_actor::GetTasks::Results::Create(tasks)));
  }
  for (const auto& [task_id, task] : actor_service->GetActiveTasks()) {
    if (registry->CheckOwnership(task_id, extension_id())) {
      tasks.push_back(BuildTaskInfo(*task));
    }
  }

  return RespondNow(
      ArgumentList(api::hwext_actor::GetTasks::Results::Create(tasks)));
}

HwextActorGetCapabilitiesFunction::HwextActorGetCapabilitiesFunction() =
    default;
HwextActorGetCapabilitiesFunction::~HwextActorGetCapabilitiesFunction() =
    default;

ExtensionFunction::ResponseAction HwextActorGetCapabilitiesFunction::Run() {
  if (!base::CommandLine::ForCurrentProcess()->HasSwitch(
      switches::kEnableNwebEx)) {
    return RespondNow(Error("Current platform is not browser."));
  }

  TRACE_EVENT0("actor", "actor::getCapabilities");

  // Must stay in sync with the ActorActionType enum in hwext_actor.idl and
  // the action types handled by json_action_converter.cc.
  static constexpr const char* kSupportedActionTypes[] = {
      "click",
  };
  api::hwext_actor::ActorCapabilities capabilities;
  capabilities.api_version = 1;
  capabilities.supported_actions =
      std::vector<std::string>(std::begin(kSupportedActionTypes),
                               std::end(kSupportedActionTypes));
  capabilities.supports_task_trace = false;
  capabilities.supports_browser_confirmation = false;
  // Limits per spec_lite (hwext_actor_api_spec_lite.md).
  capabilities.max_actions_per_batch = 32;
  capabilities.max_concurrent_tasks_per_extension = 4;
  capabilities.max_action_text_bytes = 65536;
  capabilities.max_batch_text_bytes = 262144;
  capabilities.max_action_batch_bytes = 524288;
  capabilities.max_wait_ms = 30000;
  capabilities.max_batch_execution_ms = 120000;
  capabilities.max_page_tool_input_bytes = 262144;
  capabilities.max_page_tool_output_bytes = 1048576;
  capabilities.max_load_and_extract_urls = 8;
  return RespondNow(ArgumentList(
      api::hwext_actor::GetCapabilities::Results::Create(capabilities)));
}

HwextActorCancelActionsFunction::HwextActorCancelActionsFunction() = default;
HwextActorCancelActionsFunction::~HwextActorCancelActionsFunction() = default;

ExtensionFunction::ResponseAction HwextActorCancelActionsFunction::Run() {
  if (!base::CommandLine::ForCurrentProcess()->HasSwitch(
      switches::kEnableNwebEx)) {
    return RespondNow(Error("Current platform is not browser."));
  }

  TRACE_EVENT0("actor", "actor::cancelActions");
  auto params = api::hwext_actor::CancelActions::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  auto* actor_service = actor::ActorKeyedService::Get(browser_context());
  if (!actor_service) {
    return RespondNow(Error("Incognito profile not supported."));
  }

  actor::TaskId task_id(params->task_id);

  // Owner-level isolation: only the extension that created the task may
  // cancel actions on it.
  auto* registry = HwextActorOwnerRegistry::Get(browser_context());
  if (!registry || !registry->CheckOwnership(task_id, extension_id())) {
    return RespondNow(Error("Permission denied: not the task owner."));
  }

  actor::ActorTask* task = actor_service->GetTask(task_id);
  if (!task) {
    return RespondNow(Error(
        absl::StrFormat("Task %d not found.", params->task_id)));
  }

  // Determine whether an action batch is in flight by checking the task
  // state; kActing means a performActions batch is currently executing.
  // This keeps CancelOngoingActions() untouched (void signature preserved)
  // while still reporting the spec-lite CancelActionsResult contract.
  const bool has_in_flight_batch =
      task->GetState() == actor::ActorTask::State::kActing;

  task->CancelOngoingActions();

  api::hwext_actor::CancelActionsResult cancel_result;
  cancel_result.status =
      has_in_flight_batch
          ? api::hwext_actor::CancelActionsStatus::kCancelled
          : api::hwext_actor::CancelActionsStatus::kNoActionsInProgress;

  return RespondNow(ArgumentList(
      api::hwext_actor::CancelActions::Results::Create(cancel_result)));
}

namespace {

namespace apc = optimization_guide::proto;

// Returns true if the ContentAttributeType is an actionable node type that
// should be reported to the extension as an ObservedNodeInfo.
bool IsActionableNodeType(apc::ContentAttributeType attr_type) {
  switch (attr_type) {
    case apc::CONTENT_ATTRIBUTE_ANCHOR:
    case apc::CONTENT_ATTRIBUTE_FORM:
    case apc::CONTENT_ATTRIBUTE_FORM_CONTROL:
      return true;
    default:
      return false;
  }
}

// Maps APC ContentAttributeType enum to the string value used in the IDL
// ObservedNodeInfo.attributeType.
std::string AttributeTypeToString(apc::ContentAttributeType attr_type) {
  switch (attr_type) {
    case apc::CONTENT_ATTRIBUTE_ANCHOR:
      return "anchor";
    case apc::CONTENT_ATTRIBUTE_FORM:
      return "form";
    case apc::CONTENT_ATTRIBUTE_FORM_CONTROL:
      return "formControl";
    default:
      return "unknown";
  }
}

// Collects all text content from a ContentNode and its children recursively.
std::string CollectTextContent(const apc::ContentNode& node);

// Recursively walks the APC tree and collects actionable nodes into `out`.
void CollectActionableNodes(
    const apc::ContentNode& node,
    const std::string& document_id,
    const std::map<int, std::string>& label_map,
    std::vector<api::hwext_actor::ObservedNodeInfo>& out) {
  const auto& attrs = node.content_attributes();

  if (IsActionableNodeType(attrs.attribute_type())) {
    api::hwext_actor::ObservedNodeInfo info;
    info.node_id = attrs.common_ancestor_dom_node_id();
    if (!document_id.empty()) {
      info.document_id = document_id;
    }
    info.attribute_type = AttributeTypeToString(attrs.attribute_type());

    // Extract label: prefer explicit aria-label/aria-labelledby on the node,
    // then fall back to <label for=...> association via label_map.
    if (attrs.has_label()) {
      info.node_label = attrs.label();
    } else {
      auto it = label_map.find(attrs.common_ancestor_dom_node_id());
      if (it != label_map.end()) {
        info.node_label = it->second;
      } else {
        // Fall back: collect text content from child nodes for elements
        // that have no aria-label and no <label for=...> association.
        std::string text_content = CollectTextContent(node);
        if (!text_content.empty()) {
          info.node_label = text_content;
        }
      }
    }

    // Text content.
    if (attrs.has_text_data()) {
      std::string text = attrs.text_data().text_content();
      if (!text.empty()) {
        if (text.size() > 200) {
          text.resize(200);
        }
        info.text_content = text;
      }
    }

    // Geometry.
    if (attrs.has_geometry() && attrs.geometry().has_outer_bounding_box()) {
      const auto& box = attrs.geometry().outer_bounding_box();
      info.bounding_box_x = box.x();
      info.bounding_box_y = box.y();
      info.bounding_box_width = box.width();
      info.bounding_box_height = box.height();
    }

    // Extract form control data (select, input, etc.).
    if (attrs.has_form_control_data()) {
      const auto& fcd = attrs.form_control_data();

      if (!fcd.field_value().empty()) {
        info.current_value = fcd.field_value();
      }

      if (fcd.select_options_size() > 0) {
        std::vector<std::string> option_values;
        for (const auto& opt : fcd.select_options()) {
          option_values.push_back(opt.value());
        }
        info.select_option_values = std::move(option_values);
      }
    }

    out.push_back(std::move(info));
  }

  for (const auto& child : node.children_nodes()) {
    CollectActionableNodes(child, document_id, label_map, out);
  }
}

std::string CollectTextContent(const apc::ContentNode& node) {
  std::string result;
  const auto& attrs = node.content_attributes();
  if (attrs.has_text_data() && !attrs.text_data().text_content().empty()) {
    result += attrs.text_data().text_content();
  }
  for (const auto& child : node.children_nodes()) {
    std::string child_text = CollectTextContent(child);
    if (!child_text.empty()) {
      if (!result.empty()) {
        result += " ";
      }
      result += child_text;
    }
  }
  return result;
}

// Builds a map from dom_node_id -> label text by walking the APC tree and
// finding nodes with label_for_dom_node_id set (i.e., <label for="...">
// elements whose text content should be associated with the target form
// control).
// Converts an APC proto BoundingRect to an IDL ObservedAnnotatedNode
// bounds object, per spec_lite's {x, y, width, height}.
void AddBounds(const apc::BoundingRect& box,
               api::hwext_actor::ObservedAnnotatedNode& out) {
  api::hwext_actor::BoundsDict bounds;
  bounds.x = box.x();
  bounds.y = box.y();
  bounds.width = box.width();
  bounds.height = box.height();
  out.bounds = std::move(bounds);
}

// Converts an APC proto ContentNode tree into the IDL
// ObservedAnnotatedNode tree, per spec_lite's annotatedPageContent.
void ConvertApcNode(const apc::ContentNode& node,
                    api::hwext_actor::ObservedAnnotatedNode& out) {
  const auto& attrs = node.content_attributes();
  out.node_id = attrs.common_ancestor_dom_node_id();

  // WebIDL HwextAnnotatedNode.truncatedFields is a sequence; emit it as an
  // explicit empty array rather than leaving the optional field absent so
  // consumers can always treat it as a list. The APC backend exposes no
  // per-field truncation signal yet.
  out.truncated_fields = std::vector<std::string>();

  // name: prefer explicit label (aria-label/aria-labelledby).
  if (attrs.has_label() && !attrs.label().empty()) {
    out.name = attrs.label();
  }

  // text: text content for text nodes.
  if (attrs.has_text_data() && !attrs.text_data().text_content().empty()) {
    out.text = attrs.text_data().text_content();
  }

  // geometry bounds.
  if (attrs.has_geometry() && attrs.geometry().has_outer_bounding_box()) {
    AddBounds(attrs.geometry().outer_bounding_box(), out);
  }

  // value / actions / states from form control data.
  if (attrs.has_form_control_data()) {
    const auto& fcd = attrs.form_control_data();
    if (!fcd.field_value().empty()) {
      out.value = fcd.field_value();
    }
    if (fcd.select_options_size() > 0) {
      std::vector<std::string> actions;
      for (const auto& opt : fcd.select_options()) {
        actions.push_back(opt.value());
      }
      out.actions = std::move(actions);
    }
    std::vector<std::string> states;
    if (fcd.is_checked()) {
      states.push_back("checked");
    }
    if (fcd.is_required()) {
      states.push_back("required");
    }
    if (!states.empty()) {
      out.states = std::move(states);
    }
  }

  // children.
  if (node.children_nodes_size() > 0) {
    std::vector<api::hwext_actor::ObservedAnnotatedNode> children;
    children.reserve(node.children_nodes_size());
    for (const auto& child : node.children_nodes()) {
      api::hwext_actor::ObservedAnnotatedNode child_node;
      ConvertApcNode(child, child_node);
      children.push_back(std::move(child_node));
    }
    out.children = std::move(children);
  }
}

// Validates exact-one payload membership on an already-typed
// ActorAction (the generated IDL FromValue parsed and validated each
// per-action dictionary's fields). Counting the 23 optional payload
// members here enforces the requester's WebIDL exact-one rule; zero or
// multiple payloads reject the whole batch as invalidArgument.
bool ValidateActorActionExactOne(
    const api::hwext_actor::ActorAction& action,
    std::string& error) {
  size_t payload_count = 0;
  std::string present;
  const auto tally = [&payload_count, &present](const char* name,
                                                bool has_payload) {
    if (has_payload) {
      ++payload_count;
      present = name;
    }
  };
  tally("click", action.click.has_value());
  tally("typeText", action.type_text.has_value());
  tally("scroll", action.scroll.has_value());
  tally("moveMouse", action.move_mouse.has_value());
  tally("scrollTo", action.scroll_to.has_value());
  tally("dragAndRelease", action.drag_and_release.has_value());
  tally("select", action.select.has_value());
  tally("navigate", action.navigate.has_value());
  tally("historyBack", action.history_back.has_value());
  tally("historyForward", action.history_forward.has_value());
  tally("wait", action.wait.has_value());
  tally("createTab", action.create_tab.has_value());
  tally("closeTab", action.close_tab.has_value());
  tally("activateTab", action.activate_tab.has_value());
  tally("createWindow", action.create_window.has_value());
  tally("closeWindow", action.close_window.has_value());
  tally("activateWindow", action.activate_window.has_value());
  tally("yieldToUser", action.yield_to_user.has_value());
  tally("attemptLogin", action.attempt_login.has_value());
  tally("mediaControl", action.media_control.has_value());
  tally("attemptFormFilling", action.attempt_form_filling.has_value());
  tally("attemptOtpFilling", action.attempt_otp_filling.has_value());
  tally("invokePageTool", action.invoke_page_tool.has_value());
  tally("loadAndExtractContent",
        action.load_and_extract_content.has_value());

  if (payload_count == 0) {
    error = "no recognized action payload field "
            "(expected exactly one of click/typeText/scroll/moveMouse/"
            "scrollTo/dragAndRelease/select/navigate/historyBack/"
            "historyForward/wait/createTab/closeTab/activateTab/"
            "createWindow/closeWindow/activateWindow/yieldToUser/"
            "attemptLogin/mediaControl/attemptFormFilling/"
            "attemptOtpFilling/invokePageTool/loadAndExtractContent)";
    return false;
  }
  if (payload_count > 1) {
    error = "multiple action payload fields present; exactly one is "
            "required";
    return false;
  }
  return true;
}

// Extracts the tabId carried by whichever per-action payload is present.
std::optional<int> ActorActionTabId(
    const api::hwext_actor::ActorAction& action) {
  if (action.click) {
    return action.click->tab_id;
  }
  if (action.type_text) {
    return action.type_text->tab_id;
  }
  if (action.scroll) {
    return action.scroll->tab_id;
  }
  if (action.move_mouse) {
    return action.move_mouse->tab_id;
  }
  if (action.scroll_to) {
    return action.scroll_to->tab_id;
  }
  if (action.drag_and_release) {
    return action.drag_and_release->tab_id;
  }
  if (action.select) {
    return action.select->tab_id;
  }
  if (action.wait) {
    return std::nullopt;
  }
  if (action.attempt_form_filling) {
    return action.attempt_form_filling->tab_id;
  }
  if (action.navigate) {
    return action.navigate->tab_id;
  }
  if (action.history_back) {
    return action.history_back->tab_id;
  }
  if (action.history_forward) {
    return action.history_forward->tab_id;
  }
  if (action.close_tab) {
    return action.close_tab->tab_id;
  }
  if (action.activate_tab) {
    return action.activate_tab->tab_id;
  }
  if (action.attempt_login) {
    return action.attempt_login->tab_id;
  }
  if (action.media_control) {
    return action.media_control->tab_id;
  }
  if (action.attempt_otp_filling) {
    return action.attempt_otp_filling->tab_id;
  }
  if (action.invoke_page_tool) {
    return action.invoke_page_tool->tab_id;
  }
  return std::nullopt;
}

// Conversion-side clipped APC walk, per the requester's WebIDL
// (HwextAnnotatedPageContent.nodeCount/truncated): counts emitted nodes
// into |node_count| and marks |clipped| when |max_nodes|/|max_depth|
// (negative = unlimited) drop any node. The APC backend has no
// collection-side channel, so this is a return-side clip only.
void ConvertApcNodeClipped(const apc::ContentNode& node,
                           api::hwext_actor::ObservedAnnotatedNode& out,
                           int depth,
                           long max_nodes,
                           long max_depth,
                           long& node_count,
                           bool& clipped,
                           const std::string& document_id) {
  ConvertApcNode(node, out);
  // WebIDL HwextAnnotatedNode.documentId: pushed onto every node.
  if (!document_id.empty()) {
    out.document_id = document_id;
  }
  ++node_count;

  if (node.children_nodes_size() > 0) {
    std::vector<api::hwext_actor::ObservedAnnotatedNode> children;
    for (const auto& child : node.children_nodes()) {
      if (max_nodes >= 0 && node_count >= max_nodes) {
        clipped = true;
        break;
      }
      if (max_depth >= 0 && depth + 1 >= max_depth) {
        clipped = true;
        break;
      }
      api::hwext_actor::ObservedAnnotatedNode child_node;
      ConvertApcNodeClipped(child, child_node, depth + 1,
                            max_nodes, max_depth, node_count, clipped,
                            document_id);
      children.push_back(std::move(child_node));
    }
    if (!children.empty()) {
      out.children = std::move(children);
    }
  }
}

// Builds a typed PageContext from a FetchPageContextResult, per spec_lite.
// Only the sub-items present in the caller's PageContextOptions are filled
// in the result.
api::hwext_actor::PageContext BuildPageContext(
    const page_content_annotations::FetchPageContextResult& fetch_result,
    const api::hwext_actor::PageContextOptions& obs_options,
    int tab_id,
    const std::string& tab_url) {
  api::hwext_actor::PageContext context;
  // Required identity fields, per the requester's WebIDL.
  context.tab_id = tab_id;
  if (!tab_url.empty()) {
    context.url = tab_url;
    context.origin = url::Origin::Create(GURL(tab_url)).Serialize();
  }
  context.captured_at =
      (base::Time::Now() - base::Time::UnixEpoch()).InSecondsF();

  if (obs_options.inner_text &&
      fetch_result.inner_text_result.has_value() &&
      !fetch_result.inner_text_result->inner_text.empty()) {
    api::hwext_actor::PageInnerText inner;
    inner.text = fetch_result.inner_text_result->inner_text;
    inner.truncated = fetch_result.inner_text_result->truncated;
    context.inner_text = std::move(inner);
  }

  if (fetch_result.annotated_page_content_result.has_value()) {
    const auto& apc_result = *fetch_result.annotated_page_content_result;
    const auto& apc_proto = apc_result.proto;
    if (apc_proto.has_main_frame_data()) {
      const auto& fd = apc_proto.main_frame_data();
      if (fd.has_document_identifier() &&
          fd.document_identifier().has_serialized_token()) {
        context.document_id =
            fd.document_identifier().serialized_token();
      }
    }
    std::string apc_document_id;
    if (apc_proto.has_main_frame_data() &&
        apc_proto.main_frame_data().has_document_identifier() &&
        apc_proto.main_frame_data().document_identifier()
            .has_serialized_token()) {
      apc_document_id = apc_proto.main_frame_data()
                            .document_identifier()
                            .serialized_token();
    }
    if (obs_options.annotated_page_content &&
        apc_proto.has_root_node()) {
      // WebIDL: wrap the tree with nodeCount and a truncated flag set
      // when the conversion-side clip (maxNodes/maxDepth options,
      // best-effort: the APC backend has no collection-side channel)
      // dropped any node.
      long node_count = 0;
      bool clipped = false;
      // spec_lite: maxNodes default 5000 (1..10000), maxDepth default
      // 40 (1..64).
      long max_nodes = 5000;
      long max_depth = 40;
      if (obs_options.annotated_page_content->max_nodes) {
        max_nodes = std::clamp(
            static_cast<long>(*obs_options.annotated_page_content->max_nodes),
            1L, 10000L);
      }
      if (obs_options.annotated_page_content->max_depth) {
        max_depth = std::clamp(
            static_cast<long>(*obs_options.annotated_page_content->max_depth),
            1L, 64L);
      }
      api::hwext_actor::ObservedAnnotatedNode root;
      ConvertApcNodeClipped(apc_proto.root_node(), root,
                            /*depth=*/0, max_nodes, max_depth,
                            node_count, clipped, apc_document_id);
      api::hwext_actor::ObservedAnnotatedPageContent wrapped;
      wrapped.root = std::move(root);
      wrapped.node_count = node_count;
      wrapped.truncated = clipped;
      context.annotated_page_content = std::move(wrapped);
    }
    // Page metadata (meta tags per frame), per spec_lite.
    if (obs_options.metadata && apc_result.metadata) {
      // spec_lite: metadata.names is an optional allowlist of meta tag
      // names (<=32 entries, each <=64 ASCII bytes); when present, only
      // matching tags are returned.
      std::set<std::string> name_filter;
      if (obs_options.metadata->names) {
        // spec_lite: at most 32 names; each at most 64 bytes. Extra
        // entries are dropped (bounded filter, not an error).
        size_t accepted = 0;
        for (const auto& name : *obs_options.metadata->names) {
          if (accepted >= 32) {
            break;
          }
          if (name.size() <= 64) {
            name_filter.insert(name);
            ++accepted;
          }
        }
      }
      // WebIDL HwextPageMetadata: flattened entries with frameOrigin.
      // Renderer-side clipping is not reported back (truncated stays
      // false until a blink channel exists).
      std::vector<api::hwext_actor::ObservedPageMetadataEntry> entries;
      for (const auto& frame : apc_result.metadata->frame_metadata) {
        const std::string frame_origin =
            url::Origin::Create(frame->url).Serialize();
        for (const auto& tag : frame->meta_tags) {
          if (!name_filter.empty() &&
              !name_filter.count(tag->name)) {
            continue;
          }
          api::hwext_actor::ObservedPageMetadataEntry entry;
          entry.name = tag->name;
          entry.content = tag->content;
          entry.frame_origin = frame_origin;
          entries.push_back(std::move(entry));
        }
      }
      api::hwext_actor::ObservedPageMetadata metadata;
      metadata.entries = std::move(entries);
      metadata.truncated = false;
      context.metadata = std::move(metadata);
    }
  }

  // Screenshot result, when requested via options.screenshot.
  // WebIDL HwextPageScreenshot: raw bytes + mime type + dimensions.
  // (spec_lite's maxWidth/maxHeight/format/quality have no backend
  // channel and are accepted but ignored.)
  if (obs_options.screenshot) {
    if (fetch_result.screenshot_result.has_value() &&
        fetch_result.screenshot_result->screenshot_data.size() > 0) {
      const auto& shot = *fetch_result.screenshot_result;
      api::hwext_actor::ObservedPageScreenshot screenshot;
      screenshot.data = shot.screenshot_data;
      screenshot.mime_type = shot.mime_type;
      screenshot.width = shot.dimensions.width();
      screenshot.height = shot.dimensions.height();
      context.screenshot = std::move(screenshot);
    } else if (!fetch_result.screenshot_result.has_value() &&
               !fetch_result.screenshot_result.error().empty()) {
      // expected<> error path: no structured slot for the error string
      // yet; omission below reports collectionFailed.
    }
  }

  // PDF result, when requested via options.pdf (includeBytes or
  // maxBytes). WebIDL HwextPdfContent: origin + bytes + size flag;
  // bytes withheld on size-exceeded, origin still reported.
  if (obs_options.pdf && fetch_result.pdf_result) {
    const auto& pdf = *fetch_result.pdf_result;
    api::hwext_actor::ObservedPdfContent pdf_content;
    pdf_content.origin = pdf.origin.Serialize();
    if (!pdf.size_exceeded && !pdf.bytes.empty()) {
      pdf_content.data = pdf.bytes;
    }
    pdf_content.size_limit_exceeded = pdf.size_exceeded;
    context.pdf = std::move(pdf_content);
  }

  // --- omissions (WebIDL: required): explain every requested-but-missing
  // field with a structured {field, reason} entry.
  {
    using Omission = api::hwext_actor::PageContextOmission;
    using Reason = api::hwext_actor::PageContextOmissionReason;
    std::vector<Omission> omissions;
    auto add = [&omissions](const char* field, Reason reason) {
      Omission omission;
      omission.field = field;
      omission.reason = reason;
      omissions.push_back(std::move(omission));
    };

    // innerText
    if (!obs_options.inner_text) {
      add("innerText", Reason::kNotRequested);
    } else if (!context.inner_text.has_value()) {
      add("innerText", Reason::kCollectionFailed);
    }

    // annotatedPageContent
    if (!obs_options.annotated_page_content) {
      add("annotatedPageContent", Reason::kNotRequested);
    } else if (!context.annotated_page_content.has_value()) {
      add("annotatedPageContent", Reason::kCollectionFailed);
    }

    // metadata
    if (!obs_options.metadata) {
      add("metadata", Reason::kNotRequested);
    } else if (!context.metadata.has_value()) {
      add("metadata", Reason::kCollectionFailed);
    }

    // screenshot
    if (!obs_options.screenshot) {
      add("screenshot", Reason::kNotRequested);
    } else if (!context.screenshot.has_value()) {
      // expected<> error or empty capture (collectionFailed).
      add("screenshot", Reason::kCollectionFailed);
    }

    // pdf
    if (!obs_options.pdf) {
      add("pdf", Reason::kNotRequested);
    } else if (!context.pdf.has_value()) {
      add("pdf", Reason::kCollectionFailed);
    }
    // Note: pdf sizeLimitExceeded no longer needs an omission entry:
    // the structured ObservedPdfContent carries the flag, and its
    // |data| is simply absent when exceeded, per the requester's
    // WebIDL (HwextPdfContent).

    context.omissions = std::move(omissions);
  }

  return context;
}

void BuildLabelMap(const apc::ContentNode& node,
                   std::map<int, std::string>& label_map) {
  const auto& attrs = node.content_attributes();

  if (attrs.has_label_for_dom_node_id()) {
    std::string label_text;
    if (attrs.has_label() && !attrs.label().empty()) {
      label_text = attrs.label();
    } else {
      label_text = CollectTextContent(node);
    }
    if (!label_text.empty()) {
      label_map[attrs.label_for_dom_node_id()] = label_text;
    }
  }

  for (const auto& child : node.children_nodes()) {
    BuildLabelMap(child, label_map);
  }
}

}  // namespace

// ---------------------------------------------------------------------------
// HwextActorPerformActionsFunction
// ---------------------------------------------------------------------------

HwextActorPerformActionsFunction::HwextActorPerformActionsFunction() = default;

HwextActorPerformActionsFunction::~HwextActorPerformActionsFunction() =
    default;

ExtensionFunction::ResponseAction HwextActorPerformActionsFunction::Run() {
  if (!base::CommandLine::ForCurrentProcess()->HasSwitch(
          switches::kEnableNwebEx)) {
    return RespondNow(Error("Current platform is not browser."));
  }

  TRACE_EVENT0("actor", "actor::performActions");
  auto params = api::hwext_actor::PerformActions::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  // spec_lite: options.observation requests post-action observations
  // (PageContext[]) for the acted tabs, returned via
  // PerformActionsResult.observations.
  observations_requested_ =
      params->options.has_value() &&
      params->options->observation.has_value();
  if (observations_requested_) {
    observation_options_ = params->options->observation->Clone();
  }

  // Typed per-action payloads: the IDL signature is ActorAction[], so
  // params->actions is already the generated strongly-typed sequence
  // (each per-action dictionary was validated by FromValue). Enforce
  // the exact-one payload rule per element; a violation aborts the
  // whole batch as invalidArgument.
  std::vector<api::hwext_actor::ActorAction> typed_actions;
  typed_actions.reserve(params->actions.size());
  {
    std::string validation_error;
    for (const auto& action : params->actions) {
      if (!ValidateActorActionExactOne(action, validation_error)) {
        return RespondNow(Error(
            "invalidArgument: " + validation_error));
      }
    }
    for (auto& action : params->actions) {
      typed_actions.push_back(std::move(action));
    }
  }

  // spec_lite batch bounds: 1..32 actions, request <= 512 KiB, actionId
  // unique within the batch.
  if (params->actions.empty()) {
    return RespondNow(Error("invalidArgument: actions must not be empty."));
  }
  if (params->actions.size() > 32) {
    return RespondNow(Error(
        "invalidArgument: actions exceed max 32 per batch."));
  }
  // Total serialized request payload must be <= 512 KiB, per spec_lite.
  constexpr size_t kMaxBatchBytes = 524288;
  {
    std::string serialized_args;
    base::JSONWriter::Write(args(), &serialized_args);
    if (serialized_args.size() > kMaxBatchBytes) {
      return RespondNow(Error(
          "invalidArgument: request exceeds 512 KiB batch limit."));
    }
  }
  // actionId (when present) must be unique within the batch.
  {
    std::set<std::string> seen_action_ids;
    for (const auto& action : typed_actions) {
      if (!action.action_id) {
        continue;
      }
      if (!seen_action_ids.insert(*action.action_id).second) {
        return RespondNow(Error(
            "invalidArgument: duplicate actionId '" + *action.action_id +
            "' within batch."));
      }
    }
  }

  auto* actor_service = actor::ActorKeyedService::Get(browser_context());
  if (!actor_service) {
    return RespondNow(Error("Incognito profile not supported."));
  }

  actor::TaskId task_id(params->task_id);

  // Owner-level isolation: only the extension that created the task may
  // perform actions on it.
  auto* registry = HwextActorOwnerRegistry::Get(browser_context());
  if (!registry || !registry->CheckOwnership(task_id, extension_id())) {
    return RespondNow(Error("Permission denied: not the task owner."));
  }

  actor::ActorTask* task = actor_service->GetTask(task_id);
  if (!task) {
    return RespondNow(Error(
        absl::StrFormat("Task %d not found.", params->task_id)));
  }
  // spec_lite taskBusy: reject while another batch is in flight on this
  // task. The in-flight reservation is taken here (not via ActorTask
  // state, which only turns kActing once Act() runs) to close the TOCTOU
  // window where two consecutive calls both pass during the pre-action
  // observation wait. ActorTask::Act() would otherwise overwrite the
  // pending act callback and the in-flight batch's promise would never
  // settle.
  if (!registry->TryMarkBatchInFlight(task_id)) {
    return RespondNow(Error("taskBusy: another batch is in progress."));
  }
  // The reservation is now held. Every synchronous early return below must
  // release it, otherwise the task stays permanently "busy" and all later
  // batches are rejected with taskBusy. (Asynchronous terminal paths release
  // it through RespondWithError()/RespondWithResults().)
  auto release_in_flight = [this, task_id]() {
    if (auto* owner_registry =
            HwextActorOwnerRegistry::Get(browser_context())) {
      owner_registry->ClearBatchInFlight(task_id);
    }
  };

  // Store actionIds for result correlation.
  for (const auto& action : typed_actions) {
    action_ids_.push_back(action.action_id ? *action.action_id : "");
  }

  // Collect unique tab ids referenced by the batch for the browserState
  // snapshot in the result.
  for (const auto& action : typed_actions) {
    auto tab_id = ActorActionTabId(action);
    if (tab_id && *tab_id > 0) {
      browser_tab_ids_.insert(*tab_id);
    }
  }

  // spec_lite: host permission check. For every tab this batch acts on,
  // the extension must hold host access to the tab's last committed
  // http(s) origin. Non-http(s) schemes (about:blank, chrome-extension,
  // etc.) are exempt per framework decision (blank targets are common in
  // embedded flows and the execution layer enforces its own checks).
  if (extension() && extension()->permissions_data()) {
    for (int tab_id : browser_tab_ids_) {
      content::WebContents* wc = nullptr;
      if (!ExtensionTabUtil::GetTabById(
              tab_id, browser_context(),
              /*include_incognito=*/false, &wc) ||
          !wc) {
        continue;
      }
      const GURL& url = wc->GetLastCommittedURL();
      if (!url.SchemeIsHTTPOrHTTPS()) {
        continue;
      }
      if (!extension()->permissions_data()->CanAccessPage(
              url, tab_id, /*error=*/nullptr)) {
        release_in_flight();
        return RespondNow(Error(absl::StrFormat(
            "permissionDenied: extension lacks host permission for "
            "tab %d origin (%s).",
            tab_id, url.spec())));
      }
    }
  }

  task_id_ = task_id;

  // Convert JSON actions to ToolRequests. Any conversion failure aborts the
  // whole batch (atomic validation), matching performActions semantics.
  auto convert_result = extensions::ConvertJsonActionsToToolRequests(
      typed_actions, browser_context());
  if (!convert_result.has_value()) {
    const auto& err = convert_result.error();
    release_in_flight();
    return RespondNow(Error(
        "Action at index " + base::NumberToString(err.index) +
        " failed to convert: " + err.message));
  }

  converted_requests_ = std::move(convert_result.value());

  // --- Auto-observation: collect unique tab IDs from the actions and check
  // whether any target tab lacks observation data. Tabs without observation
  // data are observed before executing (needed for TimeOfUseValidation).
  std::set<int> tab_ids_needing_observation;
  for (const auto& action : typed_actions) {
    auto tab_id = ActorActionTabId(action);
    if (tab_id && *tab_id > 0) {
      tab_ids_needing_observation.insert(*tab_id);
    }
  }

  std::vector<std::pair<int, tabs::TabInterface*>> tabs_to_observe;
  for (int tab_id : tab_ids_needing_observation) {
    content::WebContents* web_contents = nullptr;
    if (!ExtensionTabUtil::GetTabById(
            tab_id, browser_context(),
            /*include_incognito=*/false, &web_contents)) {
      continue;
    }
    // Liveness refinement input: this tab id resolved at least once in
    // this browser session (per spec_lite, destroyed vs unreachable).
    seen_alive_tab_ids_.insert(tab_id);
    tabs::TabInterface* tab =
        tabs::TabInterface::MaybeGetFromContents(web_contents);
    if (!tab) {
      // Alloy embedded: register an ArkWebActorTab on demand
      // (tabs created via chrome.windows.create never hit
      // ExtensionSetTabId). The tab is not attached to the WebContents,
      // so resolve it via the session handle factory like the converter.
      arkweb::ArkWebActorTabRegistry::GetInstance().SetTabId(web_contents,
                                                             tab_id);
      int32_t handle_value =
          tabs::SessionMappedTabHandleFactory::GetInstance()
              .GetHandleForSessionId(tab_id);
      if (handle_value != tabs::TabHandle::Null().raw_value()) {
        tab = tabs::TabHandle(handle_value).Get();
      }
    }
    if (!tab) {
      continue;
    }
    auto* tab_data = actor::ActorTabData::From(tab);
    bool has_observation =
        tab_data && tab_data->GetLastObservedPageContent() != nullptr;
    if (!has_observation) {
      tabs_to_observe.push_back({tab_id, tab});
    }
  }

  if (tabs_to_observe.empty()) {
    // All tabs have observation data (or no tabs need it), proceed directly.
    ExecuteActions();
    return RespondLater();
  }

  // Trigger auto-observation for tabs that lack data.
  pending_auto_observations_ = tabs_to_observe.size();
  observation_timeout_timer_.Start(
      FROM_HERE, base::Seconds(30),
      base::BindOnce(&HwextActorPerformActionsFunction::OnPreObservationTimeout,
                     base::Unretained(this)));
  for (const auto& [tab_id, tab] : tabs_to_observe) {
    actor_service->RequestTabObservation(
        *tab, task_id_,
        base::BindOnce(
            &HwextActorPerformActionsFunction::OnAutoObservationComplete,
            this));
  }

  return RespondLater();
}

void HwextActorPerformActionsFunction::OnPreObservationTimeout() {
  observation_timeout_timer_.Stop();
  pending_auto_observations_ = 0;
  RespondWithError(
      "Timed out waiting for pre-action tab observations.");
}

void HwextActorPerformActionsFunction::OnAutoObservationComplete(
    actor::ActorKeyedService::TabObservationResult result) {
  if (responded_) {
    // Pre-observation timeout already Responded; ignore late
    // observations.
    return;
  }
  DCHECK_GT(pending_auto_observations_, 0u);
  --pending_auto_observations_;
  if (pending_auto_observations_ == 0u) {
    // Keep the shared timeout running until the last tab completes (the
    // first completion must not stop the fallback for the remaining
    // tabs).
    observation_timeout_timer_.Stop();
    ExecuteActions();
  }
}

void HwextActorPerformActionsFunction::ExecuteActions() {
  if (responded_) {
    // A timeout (or other terminal path) already Responded; never
    // start a second Respond chain.
    return;
  }
  auto* actor_service = actor::ActorKeyedService::Get(browser_context());
  if (!actor_service) {
    // browser_context() may have been invalidated between Run() and this
    // async callback (e.g. incognito profile destroyed).
    RespondWithError("Actor service unavailable.");
    return;
  }

  actor_service->PerformActions(
      task_id_, std::move(converted_requests_),
      actor::ActorTaskMetadata(),
      base::BindOnce(
          &HwextActorPerformActionsFunction::OnActionsFinished,
          this));
}

void HwextActorPerformActionsFunction::OnActionsFinished(
    actor::mojom::ActionResultCode result_code,
    std::optional<size_t> index_of_failed_action,
    std::vector<actor::ActionResultWithLatencyInfo> action_results) {
  api::hwext_actor::PerformActionsResult result;
  result.status = extensions::ActionResultCodeToPerformActionsStatus(
      result_code, index_of_failed_action);
  for (size_t i = 0; i < action_results.size(); ++i) {
    api::hwext_actor::ActorActionResult action_result;
    if (i < action_ids_.size()) {
      action_result.action_id = action_ids_[i];
    }
    action_result.status =
        extensions::ActionResultCodeToActionStatus(
            action_results[i].result->code);
    // Surface the underlying actor result for diagnostics (spec_lite
    // ActorActionResult.message is a bounded safe-mapped text).
    std::string debug_text =
        actor::ToDebugString(*action_results[i].result);
    // spec_lite: message is a bounded (<=1024 bytes) safe-mapped text.
    // Truncate on a UTF-8 boundary to avoid emitting partial sequences.
    constexpr size_t kMaxMessageBytes = 1024;
    if (debug_text.size() > kMaxMessageBytes) {
      size_t cut = kMaxMessageBytes;
      while (cut > 0 && (debug_text[cut] & 0xC0) == 0x80) {
        --cut;
      }
      debug_text.resize(cut);
    }
    action_result.message = std::move(debug_text);
    result.results.push_back(std::move(action_result));
  }

  if (index_of_failed_action.has_value()) {
    result.failed_action_index = static_cast<int>(*index_of_failed_action);
  }

  // --- browserState snapshot (spec_lite): a lightweight view of the
  // windows/tabs the task has acted on, with liveness per tab.
  // ArkWeb embedded: windows/tabs are flat (no TabStrip); we group the
  // task's acted tabs by their owning window id and mark liveness via
  // handle resolution.
  {
    // Collect the extension tab ids referenced by this batch from the
    // original actions (payload.tabId), plus liveness from handle lookup.
    // WebIDL two-part shape: windows carry tab ids only; per-tab status
    // lives in the top-level tabs sequence.
    std::map<int, std::vector<int>> window_tab_ids;
    std::vector<api::hwext_actor::BrowserTabSnapshot> all_tabs;
    for (int tab_id : browser_tab_ids_) {
      api::hwext_actor::BrowserTabSnapshot tab_snapshot;
      tab_snapshot.tab_id = tab_id;
      // WebIDL HwextBrowserTabStatus: both never-resolved and
      // resolved-then-gone tabs map to wentAway on this embedded (no
      // TabStrip) platform; pageCrashed needs renderer-crash hooks
      // that are not wired here yet.
      tab_snapshot.status =
          api::hwext_actor::BrowserTabStatus::kWentAway;
      content::WebContents* web_contents = nullptr;
      int window_id = -1;
      if (ExtensionTabUtil::GetTabById(
              tab_id, browser_context(),
              /*include_incognito=*/false, &web_contents) &&
          web_contents) {
        window_id = ExtensionTabUtil::GetWindowIdOfTab(web_contents);
        // Tab is reachable by the extension; refine liveness via handle.
        int32_t handle_value =
            tabs::SessionMappedTabHandleFactory::GetInstance()
                .GetHandleForSessionId(tab_id);
        if (handle_value != tabs::TabHandle::Null().raw_value() &&
            tabs::TabHandle(handle_value).Get()) {
          tab_snapshot.status =
              api::hwext_actor::BrowserTabStatus::kOk;
          seen_alive_tab_ids_.insert(tab_id);
        }
      }
      if (window_id != -1) {
        window_tab_ids[window_id].push_back(tab_id);
      } else {
        // Keep tabs with unknown window under a synthetic window id 0.
        window_tab_ids[0].push_back(tab_id);
      }
      all_tabs.push_back(std::move(tab_snapshot));
    }
    // If the batch referenced no tab ids at all, still report the windows
    // that were acted on (e.g. window-only actions) with empty tab lists is
    // not possible here; snapshot stays empty per spec default.
    for (auto& [window_id, tab_id_list] : window_tab_ids) {
      api::hwext_actor::BrowserWindowSnapshot window_snapshot;
      window_snapshot.window_id = window_id;
      // Embedded platform (no TabStrip): no window activation state.
      window_snapshot.active = false;
      window_snapshot.tab_ids = tab_id_list;
      result.browser_state.windows.push_back(std::move(window_snapshot));
    }
    result.browser_state.tabs = std::move(all_tabs);
  }

  // --- Post-action observation: wait for observations of the acted tabs to
  // complete before responding. This ensures ActorTabData is updated with
  // fresh observation data before the next performActions call, avoiding
  // stale-observation failures (TOCTOU) in action sequences such as
  // scroll -> click.
  auto* actor_service = actor::ActorKeyedService::Get(browser_context());
  auto* task = actor_service ? actor_service->GetTask(task_id_) : nullptr;

  // Defer serialization until post-action observations complete so the
  // collected PageContexts can be attached to the response.
  pending_result_ = std::move(result);

  if (task) {
    auto acted_tabs = task->GetLastActedTabs();
    std::vector<std::pair<int, tabs::TabInterface*>> tabs_to_observe;
    for (const auto& tab_handle : acted_tabs) {
      tabs::TabInterface* tab = tab_handle.Get();
      if (tab && tab->GetContents()) {
        // Derive the extension-visible tabId from the tab handle via
        // the session-mapped factory (embedded SessionTabHelper ids do
        // not match extension tab ids).
        int32_t ext_tab_id =
            tabs::SessionMappedTabHandleFactory::GetInstance()
                .GetSessionIdForHandle(tab_handle.raw_value())
                .value_or(-1);
        tabs_to_observe.push_back({ext_tab_id, tab});
      }
    }

    if (tabs_to_observe.empty()) {
      RespondWithResults();
      return;
    }

    pending_post_observations_ = tabs_to_observe.size();
    observation_timeout_timer_.Start(
        FROM_HERE, base::Seconds(30),
        base::BindOnce(
            &HwextActorPerformActionsFunction::OnPostObservationTimeout,
            base::Unretained(this)));
    for (auto& [tab_id, tab] : tabs_to_observe) {
      if (observations_requested_) {
        // spec_lite: the caller asked for observations; fetch the full
        // page context (innerText + APC) and collect a typed PageContext.
        std::string tab_url;
        if (tab->GetContents()) {
          tab_url = tab->GetContents()
                        ->GetLastCommittedURL()
                        .possibly_invalid_spec();
        }
        page_content_annotations::FetchPageContextOptions fetch_options;
        const auto& obs_opts = *observation_options_;
        // spec_lite: innerText presence + maxBytes (default 65536,
        // clamped to 1..2097152). Absent -> no inner text.
        if (obs_opts.inner_text) {
          fetch_options.inner_text_bytes_limit =
              obs_opts.inner_text->max_bytes
                  ? std::clamp(*obs_opts.inner_text->max_bytes,
                               1, 2097152)
                  : 65536;
        }
        // Request the annotated page content tree (actionable mode) so
        // the observation includes the node tree and document metadata.
        fetch_options.annotated_page_content_options =
            optimization_guide::ActionableAIPageContentOptions(
                /*on_critical_path=*/true);
        // spec_lite: metadata presence + maxTags (default 32, 1..32).
        if (obs_opts.metadata) {
          fetch_options.annotated_page_content_options->max_meta_elements =
              obs_opts.metadata->max_tags
                  ? std::clamp(*obs_opts.metadata->max_tags, 1, 32)
                  : 32;
        }
        // spec_lite: pdf presence + includeBytes/maxBytes (default
        // 64 MiB, clamped 1..67108864) -> pdf_size_limit.
        if (obs_opts.pdf) {
          fetch_options.pdf_size_limit =
              obs_opts.pdf->max_bytes
                  ? std::clamp(*obs_opts.pdf->max_bytes, 1, 67108864)
                  : 67108864;
        }
        // spec_lite: screenshot presence -> capture a viewport
        // screenshot. maxWidth/maxHeight/format/quality have no backend
        // channel and are ignored.
        if (obs_opts.screenshot) {
          fetch_options.screenshot_options =
              page_content_annotations::ScreenshotOptions::ViewportOnly(
                  std::nullopt);
        }
        page_content_annotations::FetchPageContext(
            *tab->GetContents(), std::move(fetch_options),
            /*progress_listener=*/nullptr,
            base::BindOnce(
                &HwextActorPerformActionsFunction::
                    OnRequestedObservationComplete,
                this, tab_id, tab_url));
      } else {
        actor_service->RequestTabObservation(
            *tab, task_id_,
            base::BindOnce(
                &HwextActorPerformActionsFunction::
                    OnPostActionObservationComplete,
                this));
      }
    }
  } else {
    RespondWithResults();
  }
}

void HwextActorPerformActionsFunction::RespondWithError(
    const std::string& error) {
  if (responded_) {
    return;
  }
  // Release the batch in-flight reservation (spec_lite taskBusy) before
  // Responding: this call is a batch terminal path.
  if (auto* registry =
          HwextActorOwnerRegistry::Get(browser_context())) {
    registry->ClearBatchInFlight(task_id_);
  }
  responded_ = true;
  Respond(Error(error));
}

void HwextActorPerformActionsFunction::RespondWithResults() {
  if (responded_) {
    return;
  }
  responded_ = true;
  // Release the batch in-flight reservation (spec_lite taskBusy): the
  // serialized Respond is the batch terminal state.
  if (auto* registry =
          HwextActorOwnerRegistry::Get(browser_context())) {
    registry->ClearBatchInFlight(task_id_);
  }
  if (!pending_result_) {
    Respond(Error("No pending performActions result."));
    return;
  }
  if (observations_requested_) {
    pending_result_->observations = std::move(collected_observations_);
  }
  Respond(ArgumentList(api::hwext_actor::PerformActions::Results::Create(
      *pending_result_)));
}

void HwextActorPerformActionsFunction::OnRequestedObservationComplete(
    int tab_id,
    std::string tab_url,
    page_content_annotations::FetchPageContextResultCallbackArg result) {
  if (responded_) {
    // Fallback timeout already Responded; ignore late observations.
    return;
  }
  DCHECK_GT(pending_post_observations_, 0u);
  --pending_post_observations_;

  if (result.has_value() && *result) {
    collected_observations_.push_back(
        BuildPageContext(**result, *observation_options_, tab_id,
                         tab_url));
  }

  if (pending_post_observations_ == 0u) {
    observation_timeout_timer_.Stop();
    RespondWithResults();
  }
}

void HwextActorPerformActionsFunction::OnPostObservationTimeout() {
  RespondWithResults();
}

void HwextActorPerformActionsFunction::OnPostActionObservationComplete(
    actor::ActorKeyedService::TabObservationResult result) {
  if (responded_) {
    // Fallback timeout already Responded; ignore late observations.
    return;
  }
  DCHECK_GT(pending_post_observations_, 0u);
  --pending_post_observations_;
  if (pending_post_observations_ == 0u) {
    observation_timeout_timer_.Stop();
    RespondWithResults();
  }
}

// ---------------------------------------------------------------------------
// HwextActorRequestTabObservationFunction
// ---------------------------------------------------------------------------

HwextActorRequestTabObservationFunction::HwextActorRequestTabObservationFunction() =
    default;

HwextActorRequestTabObservationFunction::~HwextActorRequestTabObservationFunction() =
    default;

ExtensionFunction::ResponseAction
HwextActorRequestTabObservationFunction::Run() {
  if (!base::CommandLine::ForCurrentProcess()->HasSwitch(
          switches::kEnableNwebEx)) {
    return RespondNow(Error("Current platform is not browser."));
  }

  TRACE_EVENT0("actor", "actor::requestTabObservation");
  auto params = api::hwext_actor::RequestTabObservation::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  auto* actor_service = actor::ActorKeyedService::Get(browser_context());
  if (!actor_service) {
    return RespondNow(Error("Incognito profile not supported."));
  }

  // Resolve tab via SessionMappedTabHandleFactory (same path as
  // performActions uses for tab ID conversion).
  content::WebContents* web_contents = nullptr;
  if (!ExtensionTabUtil::GetTabById(
          params->tab_id, browser_context(),
          /*include_incognito=*/false, &web_contents)) {
    return RespondNow(Error(absl::StrFormat(
        "Tab %d not found.", params->tab_id)));
  }
  tabs::TabInterface* tab =
      tabs::TabInterface::MaybeGetFromContents(web_contents);

  if (!tab) {
    // Alloy embedded: register an ArkWebActorTab on demand. The tab is not
    // attached to the WebContents, so resolve it via the session handle
    // factory (same path as json_action_converter uses).
    arkweb::ArkWebActorTabRegistry::GetInstance().SetTabId(
        web_contents, params->tab_id);
    int32_t handle_value =
        tabs::SessionMappedTabHandleFactory::GetInstance()
            .GetHandleForSessionId(params->tab_id);
    if (handle_value != tabs::TabHandle::Null().raw_value()) {
      tab = tabs::TabHandle(handle_value).Get();
    }
  }

  if (!tab) {
    return RespondNow(Error(absl::StrFormat(
        "Tab %d not found.", params->tab_id)));
  }

  // Store URL for the result (tab may be gone by the time callback fires).
  if (tab->GetContents()) {
    observed_tab_url_ =
        tab->GetContents()->GetLastCommittedURL().possibly_invalid_spec();
  }

  actor_service->RequestTabObservation(
      *tab, actor::TaskId(),
      base::BindOnce(
          &HwextActorRequestTabObservationFunction::OnObservationFinished,
          this));

  return RespondLater();
}

void HwextActorRequestTabObservationFunction::OnObservationFinished(
    actor::ActorKeyedService::TabObservationResult result) {
  auto error_msg =
      actor::ActorKeyedService::ExtractErrorMessageIfFailed(result);

  api::hwext_actor::TabObservationResult obs_result;
  if (error_msg) {
    obs_result.ok = false;
    obs_result.error = *error_msg;
    Respond(ArgumentList(
        api::hwext_actor::RequestTabObservation::Results::Create(obs_result)));
    return;
  }

  obs_result.ok = true;
  obs_result.url = observed_tab_url_;

  // Extract actionable node info from the APC observation data.
  if (result.has_value() && *result) {
    const auto& fetch_result = **result;
    if (fetch_result.annotated_page_content_result.has_value()) {
      const auto& apc_proto =
          fetch_result.annotated_page_content_result->proto;

      // Extract document_id from main frame data.
      std::string doc_id;
      if (apc_proto.has_main_frame_data() &&
          apc_proto.main_frame_data().has_document_identifier() &&
          apc_proto.main_frame_data().document_identifier()
              .has_serialized_token()) {
        doc_id = apc_proto.main_frame_data()
                     .document_identifier()
                     .serialized_token();
      }

      // Build label map from <label for=...> associations.
      std::map<int, std::string> label_map;
      if (apc_proto.has_root_node()) {
        BuildLabelMap(apc_proto.root_node(), label_map);
      }

      std::vector<api::hwext_actor::ObservedNodeInfo> nodes;
      if (apc_proto.has_root_node()) {
        CollectActionableNodes(apc_proto.root_node(), doc_id, label_map,
                               nodes);
      }

      if (!nodes.empty()) {
        obs_result.nodes = std::move(nodes);
      }
    }
  }

  Respond(ArgumentList(
      api::hwext_actor::RequestTabObservation::Results::Create(obs_result)));
}

}  // namespace extensions
