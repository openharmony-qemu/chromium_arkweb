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

#include <gtest/gtest.h>

#include "base/functional/bind.h"
#include "base/run_loop.h"
#include "base/test/task_environment.h"
#include "base/time/time.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_context.h"

namespace OHOS::NWeb {
namespace {

constexpr history::ContextID kContextA = 1001;
constexpr history::ContextID kContextB = 1002;
constexpr history::ContextID kContextUnknown = 9999;

class NWebVisitedLinkCoordinatorTest : public testing::Test {
 protected:
  void SetUp() override {
    // Idempotent across tests (single process-lifetime instance).
    NWebVisitedLinkCoordinator::Instance().Start(
        task_environment_.GetMainThreadTaskRunner());
  }

  base::test::TaskEnvironment task_environment_{
      base::test::TaskEnvironment::MainThreadType::UI};
};

TEST_F(NWebVisitedLinkCoordinatorTest, StartRegistersFilter) {
  auto filter = history::HistoryService::GetArkWebPersistFilter();
  ASSERT_FALSE(filter.is_null());
}

TEST_F(NWebVisitedLinkCoordinatorTest, FilterFollowsSwitchTable) {
  auto filter = history::HistoryService::GetArkWebPersistFilter();
  ASSERT_FALSE(filter.is_null());

  // Unknown context: disabled by default (BR-2 / AC-1.3).
  EXPECT_FALSE(filter.Run(kContextUnknown));

  // Persist-enabled context passes the gate (AC-1.1).
  NWebVisitedLinkCoordinator::Instance().SetInstancePersist(
      kContextA, true, /*incognito=*/false);
  EXPECT_TRUE(filter.Run(kContextA));

  // Runtime off switch stops persistence (AC-2.1).
  NWebVisitedLinkCoordinator::Instance().SetInstancePersist(
      kContextA, false, /*incognito=*/false);
  EXPECT_FALSE(filter.Run(kContextA));

  // Re-enable for the RemoveSince test below.
  NWebVisitedLinkCoordinator::Instance().SetInstancePersist(
      kContextA, true, /*incognito=*/false);
  EXPECT_TRUE(filter.Run(kContextA));
}

TEST_F(NWebVisitedLinkCoordinatorTest, IncognitoAlwaysDisabled) {
  auto filter = history::HistoryService::GetArkWebPersistFilter();
  ASSERT_FALSE(filter.is_null());

  // Incognito instances are always stored disabled (BR-1 / AC-6.1).
  NWebVisitedLinkCoordinator::Instance().SetInstancePersist(
      kContextB, true, /*incognito=*/true);
  EXPECT_FALSE(filter.Run(kContextB));
}

TEST_F(NWebVisitedLinkCoordinatorTest, RemoveSinceWithoutServiceCompletes) {
  // No browser context exists in unit tests, so no HistoryService is
  // available: the removal must complete immediately deleting nothing
  // (E-3).
  base::RunLoop run_loop;
  bool completed = false;
  NWebVisitedLinkCoordinator::Instance().RemoveSince(
      base::Time::Now() - base::Days(1),
      base::BindOnce(
          [](bool* completed, base::OnceClosure quit) {
            *completed = true;
            std::move(quit).Run();
          },
          base::Unretained(&completed), run_loop.QuitClosure()));
  run_loop.Run();
  EXPECT_TRUE(completed);
}

}  // namespace
}  // namespace OHOS::NWeb
