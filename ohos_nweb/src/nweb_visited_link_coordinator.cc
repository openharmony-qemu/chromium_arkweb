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

#include "nweb_visited_link_coordinator.h"

#include <atomic>
#include <set>
#include <utility>

#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/task/task_traits.h"
#include "base/time/time.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_db_task.h"
#include "components/history/core/browser/history_database.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_thread.h"
#include "sql/statement.h"

#if BUILDFLAG(IS_ARKWEB)
#include "cef/libcef/browser/browser_context.h"
#endif

namespace OHOS::NWeb {
namespace {

// Counts visits on the history DB thread and, when the count exceeds the
// cap, resolves the cutoff time of the oldest excess record (the
// |kMaxVisitedLinkRecords|-th newest record). Records at or before the
// cutoff are the oldest excess to remove.
class VisitedLinkCapCheckDBTask : public history::HistoryDBTask {
 public:
  using DoneCallback =
      base::OnceCallback<void(int64_t visit_count, base::Time cutoff_time)>;

  explicit VisitedLinkCapCheckDBTask(DoneCallback done)
      : done_(std::move(done)) {}

  bool RunOnDBThread(history::HistoryBackend* backend,
                     history::HistoryDatabase* db) override {
    sql::Database& sql_db = db->GetDBForTesting();
    sql::Statement count_stmt(
        sql_db.GetUniqueStatement("SELECT COUNT(*) FROM visits"));
    if (count_stmt.Step()) {
      visit_count_ = count_stmt.ColumnInt64(0);
    }
    if (visit_count_ >
        NWebVisitedLinkCoordinator::kMaxVisitedLinkRecords) {
      sql::Statement cutoff_stmt(sql_db.GetUniqueStatement(
          "SELECT visit_time FROM visits ORDER BY visit_time DESC "
          "LIMIT 1 OFFSET ?"));
      cutoff_stmt.BindInt64(
          0, NWebVisitedLinkCoordinator::kMaxVisitedLinkRecords - 1);
      if (cutoff_stmt.Step()) {
        cutoff_time_ =
            base::Time::FromInternalValue(cutoff_stmt.ColumnInt64(0));
      }
    }
    return true;
  }

  void DoneRunOnMainThread() override {
    std::move(done_).Run(visit_count_, cutoff_time_);
  }

  ~VisitedLinkCapCheckDBTask() override = default;

 private:

  DoneCallback done_;
  int64_t visit_count_ = 0;
  base::Time cutoff_time_;
};

}  // namespace

// static
NWebVisitedLinkCoordinator& NWebVisitedLinkCoordinator::Instance() {
  static base::NoDestructor<NWebVisitedLinkCoordinator> instance;
  return *instance;
}

NWebVisitedLinkCoordinator::NWebVisitedLinkCoordinator() = default;

NWebVisitedLinkCoordinator::~NWebVisitedLinkCoordinator() = default;

void NWebVisitedLinkCoordinator::Start(
    scoped_refptr<base::SequencedTaskRunner> ui_runner) {
  if (started_) {
    return;
  }
  started_ = true;

  // Register the process-wide persist gate before any HistoryService is
  // created. The filter runs on the history backend sequence; it only
  // touches |map_lock_| so the unretained pointer is safe (the coordinator
  // is a process-lifetime NoDestructor singleton).
  history::HistoryService::SetArkWebPersistFilter(base::BindRepeating(
      &NWebVisitedLinkCoordinator::FilterOnBackendSequence,
      base::Unretained(this)));

  // |ui_runner| is a test-only eager binding. Production callers leave it
  // empty: content::GetUIThreadTaskRunner() is null here because this runs
  // before CefInitialize(), i.e. before ContentMainRunner::Run() creates
  // the BrowserTaskExecutor (see content/app/content_main_runner_impl.cc).
  // The runner is bound lazily by EnsureUIThreadReady() instead.
  if (ui_runner) {
    base::AutoLock lock(runner_lock_);
    ui_runner_ = std::move(ui_runner);
    ui_runner_->PostTask(
        FROM_HERE,
        base::BindOnce([](base::RepeatingTimer* timer) {
          timer->Start(
              FROM_HERE, kPeriodicCleanupInterval,
              base::BindRepeating([]() {
                NWebVisitedLinkCoordinator::Instance()
                    .EnforceRecordCap();
              }));
        },
                       base::Unretained(&cleanup_timer_)));
  }
  LOG(INFO) << "NWebVisitedLinkCoordinator persist filter registered";
}

bool NWebVisitedLinkCoordinator::EnsureUIThreadReady() {
  if (ui_runner_ready_.load(std::memory_order_acquire)) {
    return true;
  }
  base::AutoLock lock(runner_lock_);
  if (ui_runner_ready_.load(std::memory_order_relaxed)) {
    return true;
  }
  // Only valid once the browser message loop has started
  // (BrowserTaskExecutor created by ContentMainRunnerImpl::RunBrowser()).
  scoped_refptr<base::SequencedTaskRunner> runner =
      content::GetUIThreadTaskRunner();
  if (!runner) {
    // Engine initialized but the browser UI thread is not running yet;
    // retry on a later entry point.
    return false;
  }
  ui_runner_ = std::move(runner);
  ui_runner_->PostTask(
      FROM_HERE,
      base::BindOnce([](base::RepeatingTimer* timer) {
        timer->Start(
            FROM_HERE, kPeriodicCleanupInterval,
            base::BindRepeating([]() {
              NWebVisitedLinkCoordinator::Instance()
                  .EnforceRecordCap();
            }));
      },
                     base::Unretained(&cleanup_timer_)));
  ui_runner_ready_.store(true, std::memory_order_release);
  LOG(INFO) << "NWebVisitedLinkCoordinator UI sequence bound";
  return true;
}

void NWebVisitedLinkCoordinator::SetInstancePersist(
    history::ContextID context_id, bool enabled, bool incognito) {
  // Runs on the browser UI thread after the browser is created: bind the
  // UI runner (and start the cleanup timer) before any record can be
  // written for this context.
  EnsureUIThreadReady();
  base::AutoLock lock(map_lock_);
  persist_map_[context_id] = enabled && !incognito;
}

void NWebVisitedLinkCoordinator::RemoveInstancePersist(
    history::ContextID context_id) {
  base::AutoLock lock(map_lock_);
  persist_map_.erase(context_id);
}

void NWebVisitedLinkCoordinator::RemoveSince(base::Time begin,
                                             base::OnceClosure done) {
  if (!EnsureUIThreadReady() || !ui_runner_) {
    // UI sequence not bound (no engine init, or the browser message loop
    // has not started yet): nothing can have been persisted, complete
    // immediately.
    std::move(done).Run();
    return;
  }
  ui_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(&NWebVisitedLinkCoordinator::RemoveSinceOnUI,
                     base::Unretained(this), begin, std::move(done)));
}

void NWebVisitedLinkCoordinator::EnforceRecordCap() {
  if (!ui_runner_) {
    return;
  }
  if (!ui_runner_->RunsTasksInCurrentSequence()) {
    ui_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(
            [](NWebVisitedLinkCoordinator* self) {
              self->EnforceRecordCap();
            },
            base::Unretained(this)));
    return;
  }
  EnforceRecordCapOnUI();
}

bool NWebVisitedLinkCoordinator::FilterOnBackendSequence(
    history::ContextID context_id) {
  bool persist = false;
  {
    base::AutoLock lock(map_lock_);
    auto it = persist_map_.find(context_id);
    persist = it != persist_map_.end() && it->second;
  }
  if (!persist) {
    return false;
  }
  // A record is about to be written for a persist-enabled context: the
  // write implies the browser UI thread is running, so the runner is
  // available. Opportunistically schedule the record cap check
  // (coalesced to at most one post in flight).
  EnsureUIThreadReady();
  if (!ui_runner_ready_.load(std::memory_order_acquire)) {
    return true;
  }
  if (cap_check_posted_.exchange(true)) {
    return true;
  }
  ui_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](NWebVisitedLinkCoordinator* self) {
            self->cap_check_posted_.store(false);
            self->MaybeScheduleCapCheckOnUI();
          },
          base::Unretained(this)));
  return true;
}

history::HistoryService* NWebVisitedLinkCoordinator::GetHistoryService() {
#if BUILDFLAG(IS_ARKWEB)
  for (auto* cef_browser_context : CefBrowserContext::GetAll()) {
    content::BrowserContext* browser_context =
        cef_browser_context->AsBrowserContext();
    if (!browser_context || browser_context->IsOffTheRecord()) {
      continue;
    }
    Profile* profile = Profile::FromBrowserContext(browser_context);
    history::HistoryService* history_service =
        HistoryServiceFactory::GetForProfile(
            profile, ServiceAccessType::IMPLICIT_ACCESS);
    if (history_service) {
      return history_service;
    }
  }
#endif  // BUILDFLAG(IS_ARKWEB)
  return nullptr;
}

void NWebVisitedLinkCoordinator::RemoveSinceOnUI(base::Time begin,
                                                 base::OnceClosure done) {
  history::HistoryService* history_service = GetHistoryService();
  if (!history_service) {
    // No navigation has ever happened (no browser context): nothing to
    // remove, complete immediately (E-3).
    std::move(done).Run();
    return;
  }
  history_service->ExpireHistoryBetween(
      std::set<GURL>(), std::nullopt, begin, base::Time::Max(),
      /*user_initiated=*/true, std::move(done), &db_task_tracker_);
}

void NWebVisitedLinkCoordinator::MaybeScheduleCapCheckOnUI() {
  const base::TimeTicks now = base::TimeTicks::Now();
  if (now - last_cap_check_ < kCapCheckMinInterval) {
    return;
  }
  EnforceRecordCapOnUI();
}

void NWebVisitedLinkCoordinator::EnforceRecordCapOnUI() {
  if (cap_check_in_flight_) {
    return;
  }
  history::HistoryService* history_service = GetHistoryService();
  if (!history_service) {
    return;
  }
  cap_check_in_flight_ = true;
  last_cap_check_ = base::TimeTicks::Now();
  history_service->ScheduleDBTask(
      FROM_HERE,
      std::make_unique<VisitedLinkCapCheckDBTask>(
          base::BindOnce(
              [](NWebVisitedLinkCoordinator* self, int64_t visit_count,
                 base::Time cutoff_time) {
                self->OnCapCountReady(visit_count, cutoff_time);
              },
              base::Unretained(this))),
      &db_task_tracker_);
}

void NWebVisitedLinkCoordinator::OnCapCountReady(int64_t visit_count,
                                                 base::Time cutoff_time) {
  cap_check_in_flight_ = false;
  if (visit_count <= kMaxVisitedLinkRecords || cutoff_time.is_null()) {
    return;
  }
  history::HistoryService* history_service = GetHistoryService();
  if (!history_service) {
    return;
  }
  LOG(INFO) << "Visited link records exceed cap: " << visit_count << " > "
            << kMaxVisitedLinkRecords << ", expiring oldest excess";
  // Remove the oldest excess: records at or before |cutoff_time| (the
  // kMaxVisitedLinkRecords-th newest record) are deleted.
  history_service->ExpireHistoryBetween(
      std::set<GURL>(), std::nullopt, base::Time::Min(), cutoff_time,
      /*user_initiated=*/false, base::DoNothing(), &db_task_tracker_);
}

}  // namespace OHOS::NWeb
