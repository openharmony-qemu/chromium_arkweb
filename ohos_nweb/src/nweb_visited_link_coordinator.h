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

#ifndef NWEB_VISITED_LINK_COORDINATOR_H
#define NWEB_VISITED_LINK_COORDINATOR_H

#include <map>

#include "base/functional/callback.h"
#include "base/no_destructor.h"
#include "base/synchronization/lock.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/timer/timer.h"
#include "build/build_config.h"
#include "components/history/core/browser/history_context.h"

namespace base {
class Time;
class SequencedTaskRunner;
}  // namespace base

namespace history {
class HistoryService;
}

namespace OHOS::NWeb {

// Engine-level coordinator for visited link persistence (single instance per
// process, see design.md D2/D5/D6/D7/D9).
//
// - Owns the per-ContextID persist switch table consulted by the
//   HistoryBackend::AddPage gate registered via
//   history::SetArkWebPersistFilter (filter runs on the history backend
//   sequence and only touches |map_lock_|).
// - Implements the removal path (removeVisitedLinksSince) via
//   HistoryService::ExpireHistoryBetween; completion is notified on the UI
//   sequence.
// - Enforces the 20000-record cap. The cap check is opportunistically
//   scheduled from the persist filter (the write hook for persist-enabled
//   contexts) with coalescing + a minimum interval, plus a periodic timer.
//   The 30-day retention is delegated to the native HistoryBackend expirer
//   (started with kArkWebExpireDaysThreshold = 30 in chromium_src).
//
// Start() must be called once during engine initialization, before any
// browser (and thus any HistoryService) exists; it only registers the
// process-wide persist filter. The browser UI task runner is NOT available
// at that point (content::GetUIThreadTaskRunner() returns null until
// ContentMainRunner::Run() has created the BrowserTaskExecutor, i.e. until
// the browser message loop starts); it is bound lazily on the first
// runtime entry point (SetInstancePersist / persist filter hit /
// RemoveSince) via EnsureUIThreadReady().
class NWebVisitedLinkCoordinator {
 public:
  // Visited link records are bounded: at most |kMaxVisitedLinkRecords|
  // records are retained (oldest excess is removed). The 30-day retention is
  // delegated to the native HistoryBackend expirer, which ArkWeb starts with
  // kArkWebExpireDaysThreshold = 30 (see history_backend.cc in chromium_src).
  static constexpr int64_t kMaxVisitedLinkRecords = 20000;
  static constexpr base::TimeDelta kPeriodicCleanupInterval = base::Minutes(5);
  static constexpr base::TimeDelta kCapCheckMinInterval = base::Seconds(60);

  static NWebVisitedLinkCoordinator& Instance();

  NWebVisitedLinkCoordinator(const NWebVisitedLinkCoordinator&) = delete;
  NWebVisitedLinkCoordinator& operator=(const NWebVisitedLinkCoordinator&) =
      delete;

  // Registers the process-wide persist filter. Must be called once during
  // engine initialization, before CefInitialize() creates any browser
  // context (and thus any HistoryService). |ui_runner| may be provided by
  // tests to bind the UI sequence eagerly; production callers leave it
  // empty and the runner is bound lazily by EnsureUIThreadReady().
  void Start(scoped_refptr<base::SequencedTaskRunner> ui_runner = {});

  // Registers the persist switch for a WebContents-derived context. Incognito
  // instances are always stored as disabled (BR-1).
  void SetInstancePersist(history::ContextID context_id,
                          bool enabled,
                          bool incognito);

  // Removes the persist switch entry for the given context. Call when the
  // WebContents is destroyed or the context is no longer valid, to prevent
  // stale entries from leaking into future ContextID address reuse.
  void RemoveInstancePersist(history::ContextID context_id);

  // Removes visited link records changed at/after |begin| (inclusive) and
  // invokes |done| on the UI sequence when the removal completes. Completes
  // immediately (deleting nothing) when no HistoryService exists (E-3).
  void RemoveSince(base::Time begin, base::OnceClosure done);

  // Thread-safe entry: dispatches to the UI sequence and enforces the record cap.
  void EnforceRecordCap();

 private:
  friend class base::NoDestructor<NWebVisitedLinkCoordinator>;

  NWebVisitedLinkCoordinator();
  ~NWebVisitedLinkCoordinator();

  // Binds the browser UI task runner (lazily: it only exists once the
  // browser message loop is running) and starts the periodic cleanup timer
  // on it. Idempotent and thread-safe; no-op while the runner is not yet
  // available (retried on the next call). Returns true when |ui_runner_| is
  // bound.
  bool EnsureUIThreadReady();

  // Runs on the history backend sequence: consults the switch table; when
  // the context is persist-enabled (a record is about to be written),
  // opportunistically schedules the record cap check.
  bool FilterOnBackendSequence(history::ContextID context_id);

  // Returns the (creating if necessary) HistoryService of the first
  // non-off-the-record browser context, or nullptr when no context exists.
  history::HistoryService* GetHistoryService();

  // UI sequence helpers.
  void RemoveSinceOnUI(base::Time begin, base::OnceClosure done);
  void MaybeScheduleCapCheckOnUI();
  void EnforceRecordCapOnUI();
  void OnCapCountReady(int64_t visit_count, base::Time cutoff_time);

  // Guards the one-time binding of |ui_runner_| and the timer start.
  // |ui_runner_ready_| publishes |ui_runner_|: readers acquire-load it and
  // may only touch |ui_runner_| when it is set (publication pattern).
  mutable base::Lock runner_lock_;
  std::atomic<bool> ui_runner_ready_{false};
  scoped_refptr<base::SequencedTaskRunner> ui_runner_;

  mutable base::Lock map_lock_;
  std::map<history::ContextID, bool> persist_map_;

  bool started_ = false;

  // Set from the backend sequence before posting the cap check task; cleared
  // by the UI handler. Coalesces posts to at most one in flight.
  std::atomic<bool> cap_check_posted_{false};

  // UI-sequence-only state.
  base::TimeTicks last_cap_check_;
  bool cap_check_in_flight_ = false;
  base::RepeatingTimer cleanup_timer_;
  base::CancelableTaskTracker db_task_tracker_;
};

}  // namespace OHOS::NWeb

#endif  // NWEB_VISITED_LINK_COORDINATOR_H
