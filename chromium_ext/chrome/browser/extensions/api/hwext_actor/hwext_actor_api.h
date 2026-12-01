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

#ifndef CHROME_BROWSER_EXTENSIONS_API_HWEXT_ACTOR_HWEXT_ACTOR_API_H_
#define CHROME_BROWSER_EXTENSIONS_API_HWEXT_ACTOR_HWEXT_ACTOR_API_H_

#include "arkweb/build/features/features.h"
#include "chrome/browser/actor/actor_keyed_service.h"
#include "chrome/browser/actor/aggregated_journal.h"
#include "chrome/common/actor/task_id.h"
#include "base/timer/timer.h"
#include "components/optimization_guide/proto/features/actions_data.pb.h"
#include "base/values.h"
#include "extensions/browser/extension_function.h"
#include "arkweb/chromium_ext/chrome/common/extensions/api/hwext_actor.h"

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "chrome/common/actor.mojom-forward.h"

namespace base {
class TimeTicks;
}

namespace extensions {

// Base class for all hwext.actor functions. See idl for more details.
class HwextActorApiFunction : public ExtensionFunction {
 public:
  HwextActorApiFunction();

  HwextActorApiFunction(const HwextActorApiFunction&) = delete;
  HwextActorApiFunction& operator=(const HwextActorApiFunction&) = delete;

 protected:
  ~HwextActorApiFunction() override;
  bool PreRunValidation(std::string* error) override;
};

// Creates an actor task (chrome.hwext.actor.createTask).
class HwextActorCreateTaskFunction : public HwextActorApiFunction {
 public:
  HwextActorCreateTaskFunction();

  HwextActorCreateTaskFunction(const HwextActorCreateTaskFunction&) = delete;
  HwextActorCreateTaskFunction& operator=(
      const HwextActorCreateTaskFunction&) = delete;

 protected:
  ~HwextActorCreateTaskFunction() override;
  ResponseAction Run() override;

  DECLARE_EXTENSION_FUNCTION("hwext.actor.createTask", HWEXT_ACTOR_CREATETASK)
};

// Stops an actor task (chrome.hwext.actor.stopTask).
class HwextActorStopTaskFunction : public HwextActorApiFunction {
 public:
  HwextActorStopTaskFunction();

  HwextActorStopTaskFunction(const HwextActorStopTaskFunction&) = delete;
  HwextActorStopTaskFunction& operator=(
      const HwextActorStopTaskFunction&) = delete;

 protected:
  ~HwextActorStopTaskFunction() override;
  ResponseAction Run() override;

  DECLARE_EXTENSION_FUNCTION("hwext.actor.stopTask", HWEXT_ACTOR_STOPTASK)
};

// Pauses an actor task (chrome.hwext.actor.pauseTask).
class HwextActorPauseTaskFunction : public HwextActorApiFunction {
 public:
  HwextActorPauseTaskFunction();

  HwextActorPauseTaskFunction(const HwextActorPauseTaskFunction&) = delete;
  HwextActorPauseTaskFunction& operator=(
      const HwextActorPauseTaskFunction&) = delete;

 protected:
  ~HwextActorPauseTaskFunction() override;
  ResponseAction Run() override;

  DECLARE_EXTENSION_FUNCTION("hwext.actor.pauseTask", HWEXT_ACTOR_PAUSETASK)
};

// Resumes a paused actor task (chrome.hwext.actor.resumeTask).
class HwextActorResumeTaskFunction : public HwextActorApiFunction {
 public:
  HwextActorResumeTaskFunction();

  HwextActorResumeTaskFunction(const HwextActorResumeTaskFunction&) = delete;
  HwextActorResumeTaskFunction& operator=(
      const HwextActorResumeTaskFunction&) = delete;

 protected:
  ~HwextActorResumeTaskFunction() override;
  ResponseAction Run() override;

  DECLARE_EXTENSION_FUNCTION("hwext.actor.resumeTask", HWEXT_ACTOR_RESUMETASK)
};

// Gets the state of an actor task (chrome.hwext.actor.getTaskState).
class HwextActorGetTaskStateFunction : public HwextActorApiFunction {
 public:
  HwextActorGetTaskStateFunction();

  HwextActorGetTaskStateFunction(const HwextActorGetTaskStateFunction&) = delete;
  HwextActorGetTaskStateFunction& operator=(
      const HwextActorGetTaskStateFunction&) = delete;

 protected:
  ~HwextActorGetTaskStateFunction() override;
  ResponseAction Run() override;

  DECLARE_EXTENSION_FUNCTION("hwext.actor.getTaskState",
                             HWEXT_ACTOR_GETTASKSTATE)
};

// Gets all active actor tasks (chrome.hwext.actor.getTasks).
class HwextActorGetTasksFunction : public HwextActorApiFunction {
 public:
  HwextActorGetTasksFunction();

  HwextActorGetTasksFunction(const HwextActorGetTasksFunction&) = delete;
  HwextActorGetTasksFunction& operator=(
      const HwextActorGetTasksFunction&) = delete;

 protected:
  ~HwextActorGetTasksFunction() override;
  ResponseAction Run() override;

  DECLARE_EXTENSION_FUNCTION("hwext.actor.getTasks", HWEXT_ACTOR_GETTASKS)
};

// Cancels in-progress actions for a task (chrome.hwext.actor.cancelActions).
class HwextActorCancelActionsFunction : public HwextActorApiFunction {
 public:
  HwextActorCancelActionsFunction();

  HwextActorCancelActionsFunction(const HwextActorCancelActionsFunction&) =
      delete;
  HwextActorCancelActionsFunction& operator=(
      const HwextActorCancelActionsFunction&) = delete;

 protected:
  ~HwextActorCancelActionsFunction() override;
  ResponseAction Run() override;

  DECLARE_EXTENSION_FUNCTION("hwext.actor.cancelActions",
                             HWEXT_ACTOR_CANCELACTIONS)
};

// Gets the list of supported actor action types
// (chrome.hwext.actor.getCapabilities).
class HwextActorGetCapabilitiesFunction : public HwextActorApiFunction {
 public:
  HwextActorGetCapabilitiesFunction();

  HwextActorGetCapabilitiesFunction(
      const HwextActorGetCapabilitiesFunction&) = delete;
  HwextActorGetCapabilitiesFunction& operator=(
      const HwextActorGetCapabilitiesFunction&) = delete;

 protected:
  ~HwextActorGetCapabilitiesFunction() override;
  ResponseAction Run() override;

  DECLARE_EXTENSION_FUNCTION("hwext.actor.getCapabilities",
                             HWEXT_ACTOR_GETCAPABILITIES)
};

// Performs a batch of typed actor actions on a task
// (chrome.hwext.actor.performActions). Actions are validated and converted
// to ToolRequests, executed sequentially, and per-action results are
// reported through the callback.
class HwextActorPerformActionsFunction : public HwextActorApiFunction {
 public:
  HwextActorPerformActionsFunction();

  HwextActorPerformActionsFunction(const HwextActorPerformActionsFunction&) =
      delete;
  HwextActorPerformActionsFunction& operator=(
      const HwextActorPerformActionsFunction&) = delete;

 protected:
  ~HwextActorPerformActionsFunction() override;
  ResponseAction Run() override;

  DECLARE_EXTENSION_FUNCTION("hwext.actor.performActions",
                             HWEXT_ACTOR_PERFORMACTIONS)

 private:
  // Called when all actions finish (success, failure, or cancellation).
  void OnActionsFinished(
      actor::mojom::ActionResultCode result_code,
      std::optional<size_t> index_of_failed_action,
      std::vector<actor::ActionResultWithLatencyInfo> action_results);

  // Executes the stored converted_requests_ via ActorKeyedService.
  void ExecuteActions();

  // Called when pre-action auto-observation completes for a single tab.
  void OnAutoObservationComplete(
      actor::ActorKeyedService::TabObservationResult result);

  // Called when a requested (spec_lite options.observation) post-action
  // FetchPageContext completes for a single tab; collects a typed
  // PageContext. Mirrors OnPostActionObservationComplete's countdown.
  void OnRequestedObservationComplete(
      int tab_id,
      std::string tab_url,
      page_content_annotations::FetchPageContextResultCallbackArg result);

  // Called when post-action observation completes for a single tab.
  void OnPostActionObservationComplete(
      actor::ActorKeyedService::TabObservationResult result);

  // Stores actionId for each action index to correlate results.
  std::vector<std::string> action_ids_;

  // Unique tab ids referenced by the batch (payload.tabId), used to build
  // the browserState snapshot in the result.
  std::set<int> browser_tab_ids_;
  actor::TaskId task_id_;

  // Converted ToolRequests, stored while auto-observation is in flight.
  std::vector<std::unique_ptr<actor::ToolRequest>> converted_requests_;

  // Number of pending pre-action auto-observations.
  size_t pending_auto_observations_ = 0;

  // Number of pending post-action observations.
  size_t pending_post_observations_ = 0;

  // Result to serialize and send after post-action observations complete.
  // Serialization is deferred until then so the collected PageContexts can
  // be attached (they arrive asynchronously after the action batch).
  std::optional<api::hwext_actor::PerformActionsResult> pending_result_;

  // Serializes |pending_result_| (attaching collected observations when the
  // caller requested them) and responds. Safe to call more than once; late
  // observation callbacks are dropped via |responded_|.
  void RespondWithResults();

  // True when the caller requested post-action observations via
  // PerformActionsOptions.observation (spec_lite).
  bool observations_requested_ = false;

  // Typed observation results accumulated from post-action observation
  // callbacks; merged into the response before it is sent.
  std::vector<api::hwext_actor::PageContext> collected_observations_;

  // The caller's PageContextOptions (spec_lite), stored when observations
  // were requested; drives which sub-items are fetched and returned.
  std::optional<api::hwext_actor::PageContextOptions> observation_options_;

  // Tab ids that successfully resolved to a live tab at any point of this
  // batch. Used to refine the browserState liveness: a tab that resolved
  // earlier in the batch but no longer resolves is reported destroyed
  // (it existed and was destroyed), while a never-resolved id stays
  // unreachable, per spec_lite's Liveness.
  std::set<int> seen_alive_tab_ids_;

  // Timeout guards so a lost observation callback can never leave the
  // extension call pending forever (pre-action never reaches
  // ExecuteActions, post-action never Responds). See cr review: the
  // underlying FetchPageContext has its own timeouts, but defensive
  // fallbacks here keep the promise resolution guarantee at this layer.
  void OnPreObservationTimeout();
  void OnPostObservationTimeout();

  // Responds with |error| exactly once: sets |responded_| first so late
  // observation callbacks (pre- and post-action) are dropped instead of
  // double-Responding or touching a function object that already
  // Responded. All Respond() calls in this class must go through here or
  // RespondWithResults().
  void RespondWithError(const std::string& error);
  bool responded_ = false;
  base::OneShotTimer observation_timeout_timer_;
};

// Requests a tab observation, populating ActorTabData so subsequent
// performActions calls have observation data for TimeOfUseValidation
// (chrome.hwext.actor.requestTabObservation).
class HwextActorRequestTabObservationFunction : public HwextActorApiFunction {
 public:
  HwextActorRequestTabObservationFunction();

  HwextActorRequestTabObservationFunction(
      const HwextActorRequestTabObservationFunction&) = delete;
  HwextActorRequestTabObservationFunction& operator=(
      const HwextActorRequestTabObservationFunction&) = delete;

 protected:
  ~HwextActorRequestTabObservationFunction() override;
  ResponseAction Run() override;

  DECLARE_EXTENSION_FUNCTION("hwext.actor.requestTabObservation",
                             HWEXT_ACTOR_REQUESTTABOBSERVATION)

 private:
  // Called when the observation completes.
  void OnObservationFinished(
      actor::ActorKeyedService::TabObservationResult result);

  // Store tab URL for the result callback (tab may be gone by then).
  std::string observed_tab_url_;
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_HWEXT_ACTOR_HWEXT_ACTOR_API_H_
