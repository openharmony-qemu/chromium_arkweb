/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#include <stdint.h>

#include "arkweb/chromium_ext/third_party/blink/renderer/platform/instrumentation/resource_coordinator/document_resource_coordinator_utils.h"
#include "base/functional/bind.h"
#include "base/test/task_environment.h"
#include "components/performance_manager/public/mojom/coordination_unit.mojom-blink.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/platform/browser_interface_broker_proxy.h"
#include "third_party/blink/renderer/platform/instrumentation/resource_coordinator/document_resource_coordinator.h"
#include "third_party/blink/renderer/platform/runtime_enabled_features.h"

namespace blink {

namespace {

using performance_manager::mojom::blink::DocumentCoordinationUnit;

// RuntimeEnabledFeaturesBase keeps its Set*() methods protected; expose the
// one under test through a public wrapper (the standard blink unittest idiom).
class TestRuntimeEnabledFeatures : public RuntimeEnabledFeaturesBase {
 public:
  static void SetPerformanceManagerInstrumentationEnabledForTest(bool enabled) {
    SetPerformanceManagerInstrumentationEnabled(enabled);
  }
};

// Minimal in-process implementation of the DocumentCoordinationUnit mojo
// interface. It only records the arguments seen by
// OnFormEditingStateChanged(); all other methods are no-ops so the receiver
// stays alive without driving the whole performance manager stack.
class FakeDocumentCoordinationUnit : public DocumentCoordinationUnit {
 public:
  FakeDocumentCoordinationUnit() = default;
  ~FakeDocumentCoordinationUnit() override = default;

  uint64_t last_form_id() const { return last_form_id_; }
  bool last_did_submit() const { return last_did_submit_; }
  int form_event_count() const { return form_event_count_; }

  void SetNetworkAlmostIdle() override {}
  void SetLifecycleState(
      ::performance_manager::mojom::blink::LifecycleState state) override {}
  void SetHasNonEmptyBeforeUnload(bool has_nonempty_beforeunload) override {}
  void SetHadFormInteraction() override {}
  void SetHadUserEdits() override {}
  void OnStartedUsingWebRTC() override {}
  void OnStoppedUsingWebRTC() override {}
  void SetIsAdFrame(bool is_ad_frame) override {}
  void OnNonPersistentNotificationCreated() override {}
  void OnFirstContentfulPaint(
      ::base::TimeDelta time_since_navigation_start) override {}
  void OnWebMemoryMeasurementRequested(
      ::performance_manager::mojom::blink::WebMemoryMeasurement::Mode mode,
      OnWebMemoryMeasurementRequestedCallback callback) override {}
  void OnFormEditingStateChanged(uint64_t form_id, bool did_submit) override {
    last_form_id_ = form_id;
    last_did_submit_ = did_submit;
    ++form_event_count_;
  }
  void OnFreezingOriginTrialOptOut() override {}

 private:
  uint64_t last_form_id_ = 0;
  bool last_did_submit_ = false;
  int form_event_count_ = 0;
};

// Points at the most recently bound FakeDocumentCoordinationUnit. The mojo
// self-owned receiver owns the implementation object; the pointer stays valid
// while the receiver is alive, which is as long as the coordinator's remote
// keeps the pipe open.
FakeDocumentCoordinationUnit* g_fake_service = nullptr;

void BindFakeDocumentCoordinationUnit(mojo::ScopedMessagePipeHandle handle) {
  auto impl = std::make_unique<FakeDocumentCoordinationUnit>();
  g_fake_service = impl.get();
  mojo::MakeSelfOwnedReceiver(
      std::move(impl),
      mojo::PendingReceiver<DocumentCoordinationUnit>(std::move(handle)));
}

}  // namespace

class DocumentResourceCoordinatorUtilsTest : public testing::Test {
 public:
  DocumentResourceCoordinatorUtilsTest() = default;
  DocumentResourceCoordinatorUtilsTest(
      const DocumentResourceCoordinatorUtilsTest&) = delete;
  DocumentResourceCoordinatorUtilsTest& operator=(
      const DocumentResourceCoordinatorUtilsTest&) = delete;

  ~DocumentResourceCoordinatorUtilsTest() override = default;

  void SetUp() override {
    // MaybeCreate() must observe the flag to instantiate the coordinator.
    TestRuntimeEnabledFeatures::SetPerformanceManagerInstrumentationEnabledForTest(true);
    broker_ = &GetEmptyBrowserInterfaceBroker();
    g_fake_service = nullptr;
  }

  void TearDown() override {
    // Drop the test binder so other tests are unaffected.
    broker_->SetBinderForTesting(DocumentCoordinationUnit::Name_, {});
    TestRuntimeEnabledFeatures::SetPerformanceManagerInstrumentationEnabledForTest(false);
    g_fake_service = nullptr;
  }

 protected:
  // Registers a FakeDocumentCoordinationUnit for the interface requests made
  // through the (empty) browser interface broker.
  void InstallFakeService() {
    broker_->SetBinderForTesting(
        DocumentCoordinationUnit::Name_,
        base::BindRepeating(BindFakeDocumentCoordinationUnit));
  }

  BrowserInterfaceBrokerProxy& broker() { return *broker_; }
  FakeDocumentCoordinationUnit* fake() const { return g_fake_service; }
  base::test::TaskEnvironment task_environment_;

 private:
  raw_ptr<BrowserInterfaceBrokerProxy> broker_ = nullptr;
};

// Coverage-instrumented builds normally flush the LLVM counters from an
// atexit handler in the profile runtime, but the test process exit path does
// not run it. A global test environment dumps the whole accumulated counter
// state once every test has finished, regardless of the order in which the
// suites run. The weak symbol is null in non-instrumented builds, making
// this a no-op.
extern "C" __attribute__((weak)) int __llvm_profile_write_file(void);
namespace {
class CoverageFlushEnvironment : public testing::Environment {
 public:
  void TearDown() override {
    if (__llvm_profile_write_file) {
      __llvm_profile_write_file();
    }
  }
};

// Static initialization runs before main(), so the environment is
// registered before RUN_ALL_TESTS() and TearDown() runs after every test.
const bool kCoverageFlushRegistered = [] {
  testing::AddGlobalTestEnvironment(new CoverageFlushEnvironment);
  return true;
}();
}  // namespace

// The utils object is created together with the coordinator, and forwards form
// editing state over mojo when the service is bound.
TEST_F(DocumentResourceCoordinatorUtilsTest, ForwardsFormEditingStateChanged) {
  InstallFakeService();

  auto coordinator = DocumentResourceCoordinator::MaybeCreate(broker());
  ASSERT_NE(coordinator, nullptr);
  ASSERT_NE(coordinator->coordinator_utils_, nullptr);

  coordinator->coordinator_utils_->OnFormEditingStateChanged(42, true);
  coordinator->coordinator_utils_->OnFormEditingStateChanged(7, false);
  task_environment_.RunUntilIdle();

  ASSERT_NE(fake(), nullptr);
  EXPECT_EQ(fake()->form_event_count(), 2);
  EXPECT_EQ(fake()->last_form_id(), 7u);
  EXPECT_FALSE(fake()->last_did_submit());
}

// With no binder registered the remote stays unbound, which must hit the
// early-out instead of dereferencing an unbound remote.
TEST_F(DocumentResourceCoordinatorUtilsTest,
       UnboundServiceReturnsEarlyWithoutCrashing) {
  auto coordinator = DocumentResourceCoordinator::MaybeCreate(broker());
  ASSERT_NE(coordinator, nullptr);
  ASSERT_NE(coordinator->coordinator_utils_, nullptr);

  coordinator->coordinator_utils_->OnFormEditingStateChanged(1, true);
  task_environment_.RunUntilIdle();
}

// A utils constructed around a null coordinator must be a safe no-op.
TEST_F(DocumentResourceCoordinatorUtilsTest, NullCoordinatorIsNoOp) {
  {
    DocumentResourceCoordinatorUtils utils(nullptr);
    utils.OnFormEditingStateChanged(1, true);
  }
  SUCCEED();
}

// When instrumentation is disabled MaybeCreate() returns nullptr.
TEST_F(DocumentResourceCoordinatorUtilsTest,
       MaybeCreateReturnsNullWhenDisabled) {
  TestRuntimeEnabledFeatures::SetPerformanceManagerInstrumentationEnabledForTest(false);
  EXPECT_EQ(DocumentResourceCoordinator::MaybeCreate(broker()), nullptr);
    if (__llvm_profile_write_file) {
      __llvm_profile_write_file();
    }
}

// The LLVM coverage counters are flushed from a global test environment's
// TearDown() (declared near the top of this file), which runs after every
// test has finished instead of relying on test ordering.

}  // namespace blink
