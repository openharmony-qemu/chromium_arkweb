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

#include "arkweb/chromium_ext/third_party/blink/renderer/modules/ai/on_device_translation/language_detector_ohos.h"

#include "base/task/single_thread_task_runner.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/mojom/ai/ai_manager.mojom-blink.h"
#include "third_party/blink/public/mojom/ai/model_streaming_responder.mojom-blink.h"
#include "third_party/blink/public/platform/task_type.h"
#include "third_party/blink/renderer/bindings/core/v8/script_promise_tester.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_binding_for_testing.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_abort_controller.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_create_monitor_callback.h"
#include "third_party/blink/renderer/core/dom/abort_controller.h"
#include "third_party/blink/renderer/core/dom/dom_exception.h"
#include "third_party/blink/renderer/modules/ai/on_device_translation/language_detector.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/modules/ai/on_device_translation/resolver_with_abort_signal.h"
#include "third_party/blink/renderer/platform/testing/task_environment.h"
#include "third_party/blink/renderer/platform/testing/unit_test_helpers.h"

namespace blink {
namespace {

class TestLanguageDetectorOHOS final
    : public GarbageCollected<TestLanguageDetectorOHOS>,
      public LanguageDetectorOHOS {
 public:
  explicit TestLanguageDetectorOHOS(ScriptState* script_state)
      : LanguageDetectorOHOS(script_state) {}

  using LanguageDetectorOHOS::Detect;
  using LanguageDetectorOHOS::HandleDetectionAbortSignal;
  using LanguageDetectorOHOS::HandleDetectionError;
  using LanguageDetectorOHOS::HandleDetectionSuccess;
  using LanguageDetectorOHOS::ParseDetectionResults;

  bool IsRemoteBound() const { return remote_.is_bound(); }

  void Trace(Visitor* visitor) const override {
    LanguageDetectorOHOS::Trace(visitor);
  }
};

class MockAILanguageDetector final : public mojom::blink::AILanguageDetector {
 public:
  mojo::PendingRemote<mojom::blink::AILanguageDetector> BindRemote() {
    return receiver_.BindNewPipeAndPassRemote();
  }

  void FlushForTesting() { receiver_.FlushForTesting(); }

  void Detect(const String& input,
              mojo::PendingRemote<mojom::blink::ModelStreamingResponder>
                  responder) override {
    last_input_ = input;
    responder_ = std::move(responder);
  }

  String last_input_;
  mojo::PendingRemote<mojom::blink::ModelStreamingResponder> responder_;

 private:
  mojo::Receiver<mojom::blink::AILanguageDetector> receiver_{this};
};

TEST(LanguageDetectorOHOSTest, InvalidJsonReturnsUndeterminedLanguage) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions = detector->ParseDetectionResults("not-json");

  ASSERT_EQ(predictions.size(), 1u);
  EXPECT_EQ(predictions[0].language, "und");
  EXPECT_FLOAT_EQ(predictions[0].score, 1.0f);
}

TEST(LanguageDetectorOHOSTest,
     EmptyOrMalformedListReturnsUndeterminedLanguage) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions = detector->ParseDetectionResults(
      R"([{"language":"en"},{"score":0.5},17])");

  ASSERT_EQ(predictions.size(), 1u);
  EXPECT_EQ(predictions[0].language, "und");
  EXPECT_FLOAT_EQ(predictions[0].score, 1.0f);
}

TEST(LanguageDetectorOHOSTest, ValidPredictionsAppendUnknownConfidence) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions = detector->ParseDetectionResults(
      R"([{"language":"en","score":0.6},{"language":"fr","score":0.25},])");

  ASSERT_EQ(predictions.size(), 3u);
  EXPECT_EQ(predictions[0].language, "en");
  EXPECT_FLOAT_EQ(predictions[0].score, 0.6f);
  EXPECT_EQ(predictions[1].language, "fr");
  EXPECT_FLOAT_EQ(predictions[1].score, 0.25f);
  EXPECT_EQ(predictions[2].language, "unknown");
  EXPECT_FLOAT_EQ(predictions[2].score, 0.15f);
}

TEST(LanguageDetectorOHOSTest, BindRemoteBindsDetectorInterface) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());
  MockAILanguageDetector mock_detector;
  scoped_refptr<base::SequencedTaskRunner> task_runner =
      scope.GetExecutionContext()->GetTaskRunner(TaskType::kInternalDefault);

  detector->BindRemote(mock_detector.BindRemote(), task_runner);

  EXPECT_TRUE(detector->IsRemoteBound());
}

TEST(LanguageDetectorOHOSTest, DetectForwardsInputToRemote) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());
  MockAILanguageDetector mock_detector;
  scoped_refptr<base::SequencedTaskRunner> task_runner =
      scope.GetExecutionContext()->GetTaskRunner(TaskType::kInternalDefault);
  detector->BindRemote(mock_detector.BindRemote(), task_runner);
  auto* resolver = MakeGarbageCollected<
      ResolverWithAbortSignal<IDLSequence<LanguageDetectionResult>>>(
      scope.GetScriptState(), nullptr);

  detector->Detect(scope.GetScriptState(), "hello", nullptr, task_runner,
                   resolver);
  mock_detector.FlushForTesting();

  EXPECT_EQ(mock_detector.last_input_, "hello");
  EXPECT_TRUE(mock_detector.responder_.is_valid());
}

TEST(LanguageDetectorOHOSTest, HandleDetectionSuccessResolvesPromise) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());
  auto* resolver = MakeGarbageCollected<
      ResolverWithAbortSignal<IDLSequence<LanguageDetectionResult>>>(
      scope.GetScriptState(), nullptr);
  ScriptPromiseTester promise_tester(scope.GetScriptState(),
                                     resolver->Promise());

  detector->HandleDetectionSuccess(
      resolver, R"([{"language":"en","score":0.8}])", nullptr);
  promise_tester.WaitUntilSettled();

  EXPECT_TRUE(promise_tester.IsFulfilled());
}

TEST(LanguageDetectorOHOSTest, HandleDetectionErrorRejectsPromise) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());
  auto* resolver = MakeGarbageCollected<
      ResolverWithAbortSignal<IDLSequence<LanguageDetectionResult>>>(
      scope.GetScriptState(), nullptr);
  ScriptPromiseTester promise_tester(scope.GetScriptState(),
                                     resolver->Promise());

  detector->HandleDetectionError(
      resolver, MakeGarbageCollected<DOMException>(
                    DOMExceptionCode::kUnknownError, "detection failed"));
  promise_tester.WaitUntilSettled();

  EXPECT_TRUE(promise_tester.IsRejected());
}

TEST(LanguageDetectorOHOSTest, HandleDetectionAbortSignalRejectsPromise) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());
  auto* resolver = MakeGarbageCollected<
      ResolverWithAbortSignal<IDLSequence<LanguageDetectionResult>>>(
      scope.GetScriptState(), nullptr);
  ScriptPromiseTester promise_tester(scope.GetScriptState(),
                                     resolver->Promise());
  AbortController* controller = AbortController::Create(scope.GetScriptState());
  controller->abort(scope.GetScriptState());

  detector->HandleDetectionAbortSignal(resolver, controller->signal(),
                                       scope.GetScriptState());
  promise_tester.WaitUntilSettled();

  EXPECT_TRUE(promise_tester.IsRejected());
}

TEST(LanguageDetectorOHOSTest, HandleDetectionAbortSignalIgnoresNullSignal) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());
  auto* resolver = MakeGarbageCollected<
      ResolverWithAbortSignal<IDLSequence<LanguageDetectionResult>>>(
      scope.GetScriptState(), nullptr);
  ScriptPromiseTester promise_tester(scope.GetScriptState(),
                                     resolver->Promise());

  detector->HandleDetectionAbortSignal(resolver, nullptr,
                                       scope.GetScriptState());
  scope.GetIsolate()->PerformMicrotaskCheckpoint();

  EXPECT_FALSE(promise_tester.IsFulfilled());
  EXPECT_FALSE(promise_tester.IsRejected());
}

// Branch: empty string input -> result.has_value() == false
TEST(LanguageDetectorOHOSTest, EmptyStringReturnsUndeterminedLanguage) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions = detector->ParseDetectionResults("");

  ASSERT_EQ(predictions.size(), 1u);
  EXPECT_EQ(predictions[0].language, "und");
  EXPECT_FLOAT_EQ(predictions[0].score, 1.0f);
}

// Branch: valid JSON empty array -> predictions.empty() == true
TEST(LanguageDetectorOHOSTest, EmptyArrayReturnsUndeterminedLanguage) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions = detector->ParseDetectionResults("[]");

  ASSERT_EQ(predictions.size(), 1u);
  EXPECT_EQ(predictions[0].language, "und");
  EXPECT_FLOAT_EQ(predictions[0].score, 1.0f);
}

// Branch: array with only non-dict element -> is_dict() == false
TEST(LanguageDetectorOHOSTest, NonDictElementSkipsAndReturnsUnd) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions = detector->ParseDetectionResults(R"(["just a string"])");

  ASSERT_EQ(predictions.size(), 1u);
  EXPECT_EQ(predictions[0].language, "und");
  EXPECT_FLOAT_EQ(predictions[0].score, 1.0f);
}

// Branch: dict missing "language" key -> language == nullptr
TEST(LanguageDetectorOHOSTest, DictMissingLanguageSkipsAndReturnsUnd) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions = detector->ParseDetectionResults(R"([{"score":0.5}])");

  ASSERT_EQ(predictions.size(), 1u);
  EXPECT_EQ(predictions[0].language, "und");
  EXPECT_FLOAT_EQ(predictions[0].score, 1.0f);
}

// Branch: dict missing "score" key -> score == nullopt
TEST(LanguageDetectorOHOSTest, DictMissingScoreSkipsAndReturnsUnd) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions = detector->ParseDetectionResults(R"([{"language":"en"}])");

  ASSERT_EQ(predictions.size(), 1u);
  EXPECT_EQ(predictions[0].language, "und");
  EXPECT_FLOAT_EQ(predictions[0].score, 1.0f);
}

// Branch: empty dict, both language and score missing
TEST(LanguageDetectorOHOSTest, EmptyDictSkipsAndReturnsUnd) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions = detector->ParseDetectionResults("[{}]");

  ASSERT_EQ(predictions.size(), 1u);
  EXPECT_EQ(predictions[0].language, "und");
  EXPECT_FLOAT_EQ(predictions[0].score, 1.0f);
}

// Branch: valid JSON but not a list (dict) -> ReadList returns nullopt
TEST(LanguageDetectorOHOSTest, NonListJsonReturnsUnd) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions =
      detector->ParseDetectionResults(R"({"language":"en","score":0.5})");

  ASSERT_EQ(predictions.size(), 1u);
  EXPECT_EQ(predictions[0].language, "und");
  EXPECT_FLOAT_EQ(predictions[0].score, 1.0f);
}

// Branch: single prediction with score=0 -> cumulative_confidence=0,
// unknown score=1.0
TEST(LanguageDetectorOHOSTest, SinglePredictionScoreZeroUnknownFullConfidence) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions =
      detector->ParseDetectionResults(R"([{"language":"en","score":0.0}])");

  ASSERT_EQ(predictions.size(), 2u);
  EXPECT_EQ(predictions[0].language, "en");
  EXPECT_FLOAT_EQ(predictions[0].score, 0.0f);
  EXPECT_EQ(predictions[1].language, "unknown");
  EXPECT_FLOAT_EQ(predictions[1].score, 1.0f);
}

// Branch: extra keys in dict are ignored
TEST(LanguageDetectorOHOSTest, DictWithExtraKeysIgnoresExtras) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions = detector->ParseDetectionResults(
      R"([{"language":"ja","score":0.9,"extra":"ignored","index":3}])");

  ASSERT_EQ(predictions.size(), 2u);
  EXPECT_EQ(predictions[0].language, "ja");
  EXPECT_FLOAT_EQ(predictions[0].score, 0.9f);
  EXPECT_EQ(predictions[1].language, "unknown");
  EXPECT_FLOAT_EQ(predictions[1].score, 0.1f);
}

// Branch: cumulative confidence sums to 1.0 -> unknown score=0
TEST(LanguageDetectorOHOSTest, CumulativeConfidenceOneUnknownScoreZero) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions = detector->ParseDetectionResults(
      R"([{"language":"en","score":0.6},{"language":"zh","score":0.4}])");

  ASSERT_EQ(predictions.size(), 3u);
  EXPECT_EQ(predictions[0].language, "en");
  EXPECT_FLOAT_EQ(predictions[0].score, 0.6f);
  EXPECT_EQ(predictions[1].language, "zh");
  EXPECT_FLOAT_EQ(predictions[1].score, 0.4f);
  EXPECT_EQ(predictions[2].language, "unknown");
  EXPECT_FLOAT_EQ(predictions[2].score, 0.0f);
}

// Branch: mixed valid and invalid elements, only valid ones are parsed
TEST(LanguageDetectorOHOSTest, MixedValidInvalidOnlyParsesValid) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  auto* detector =
      MakeGarbageCollected<TestLanguageDetectorOHOS>(scope.GetScriptState());

  auto predictions = detector->ParseDetectionResults(
      R"(["str", {"language":"en","score":0.5}, {"score":0.3}, )"
      R"({"language":"zh","score":0.5}])");

  ASSERT_EQ(predictions.size(), 3u);
  EXPECT_EQ(predictions[0].language, "en");
  EXPECT_FLOAT_EQ(predictions[0].score, 0.5f);
  EXPECT_EQ(predictions[1].language, "zh");
  EXPECT_FLOAT_EQ(predictions[1].score, 0.5f);
  EXPECT_EQ(predictions[2].language, "unknown");
  EXPECT_FLOAT_EQ(predictions[2].score, 0.0f);
}

// Fake AIManager bound via the frame broker so LanguageDetectorCreateTask
// exercises the CreateLanguageDetector path without a browser process.
// Only CreateLanguageDetector needs a body; every other method is a no-op.
class FakeAIManager : public mojom::blink::AIManager {
 public:
  void Bind(mojo::PendingReceiver<mojom::blink::AIManager> receiver) {
    receiver_.Bind(std::move(receiver),
                   scope_->GetExecutionContext()->GetTaskRunner(
                       TaskType::kInternalDefault));
  }

  CreateLanguageDetectorCallback take_create_callback() {
    return std::move(create_callback_);
  }

  void CreateLanguageDetector(
      CreateLanguageDetectorCallback callback) override {
    create_callback_ = std::move(callback);
  }

  void set_scope(V8TestingScope* scope) { scope_ = scope; }

 private:
  void CanCreateLanguageModel(
      mojom::blink::AILanguageModelCreateOptionsPtr options,
      CanCreateLanguageModelCallback callback) override {}
  void CreateLanguageModel(
      mojo::PendingRemote<mojom::blink::AIManagerCreateLanguageModelClient>
          client,
      mojom::blink::AILanguageModelCreateOptionsPtr options) override {}
  void CanCreateSummarizer(
      mojom::blink::AISummarizerCreateOptionsPtr options,
      CanCreateSummarizerCallback callback) override {}
  void CreateSummarizer(
      mojo::PendingRemote<mojom::blink::AIManagerCreateSummarizerClient>
          client,
      mojom::blink::AISummarizerCreateOptionsPtr options) override {}
  void GetLanguageModelParams(
      GetLanguageModelParamsCallback callback) override {}
  void CanCreateWriter(mojom::blink::AIWriterCreateOptionsPtr options,
                       CanCreateWriterCallback callback) override {}
  void CreateWriter(
      mojo::PendingRemote<mojom::blink::AIManagerCreateWriterClient> client,
      mojom::blink::AIWriterCreateOptionsPtr options) override {}
  void CanCreateRewriter(mojom::blink::AIRewriterCreateOptionsPtr options,
                         CanCreateRewriterCallback callback) override {}
  void CreateRewriter(
      mojo::PendingRemote<mojom::blink::AIManagerCreateRewriterClient> client,
      mojom::blink::AIRewriterCreateOptionsPtr options) override {}
  void CanCreateProofreader(
      mojom::blink::AIProofreaderCreateOptionsPtr options,
      CanCreateProofreaderCallback callback) override {}
  void CreateProofreader(
      mojo::PendingRemote<mojom::blink::AIManagerCreateProofreaderClient>
          client,
      mojom::blink::AIProofreaderCreateOptionsPtr options) override {}
  void AddModelDownloadProgressObserver(
      mojo::PendingRemote<mojom::blink::ModelDownloadProgressObserver>
          observer_remote) override {}

  V8TestingScope* scope_ = nullptr;
  mojo::Receiver<mojom::blink::AIManager> receiver_{this};
  CreateLanguageDetectorCallback create_callback_;
};

// RAII helper installing the FakeAIManager binder on the frame broker.
class ScopedFakeAIManager {
 public:
  explicit ScopedFakeAIManager(V8TestingScope* scope) : scope_(scope) {
    fake_manager_.set_scope(scope);
    scope->GetWindow().GetBrowserInterfaceBroker().SetBinderForTesting(
        mojom::blink::AIManager::Name_,
        BindRepeating(
            [](FakeAIManager* fake_manager,
         mojo::ScopedMessagePipeHandle handle) {
              fake_manager->Bind(
                  mojo::PendingReceiver<mojom::blink::AIManager>(
                      std::move(handle)));
            },
            base::Unretained(&fake_manager_)));
  }

  ~ScopedFakeAIManager() {
    scope_->GetWindow().GetBrowserInterfaceBroker().SetBinderForTesting(
        mojom::blink::AIManager::Name_, {});
  }

  FakeAIManager& fake() { return fake_manager_; }

 private:
  raw_ptr<V8TestingScope> scope_;
  FakeAIManager fake_manager_;
};

// Branch: CreateTask issues CreateLanguageDetector on the bound AIManager.
TEST(LanguageDetectorOHOSTest, CreateTaskCallsCreateLanguageDetector) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  ScopedFakeAIManager fake_manager(&scope);
  auto* resolver = MakeGarbageCollected<
      ScriptPromiseResolver<LanguageDetector>>(scope.GetScriptState());
  ScriptPromiseTester promise_tester(scope.GetScriptState(),
                                     resolver->Promise());
  auto* options = LanguageDetectorCreateOptions::Create();

  LanguageDetectorOHOS::CreateTask(scope.GetScriptState(), resolver, options);
  test::RunPendingTasks();

  // The FakeAIManager captured the CreateLanguageDetector callback. Drop it
  // without replying so the RejectOnDestruction cleanup also runs.
  fake_manager.fake().take_create_callback().Reset();
  test::RunPendingTasks();
  promise_tester.WaitUntilSettled();

  EXPECT_TRUE(promise_tester.IsRejected());
}

// Branch: OnResult with a null pending remote rejects the resolver.
TEST(LanguageDetectorOHOSTest, CreateTaskNullRemoteRejectsWithUnknownError) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  ScopedFakeAIManager fake_manager(&scope);
  auto* resolver = MakeGarbageCollected<
      ScriptPromiseResolver<LanguageDetector>>(scope.GetScriptState());
  ScriptPromiseTester promise_tester(scope.GetScriptState(),
                                     resolver->Promise());
  auto* options = LanguageDetectorCreateOptions::Create();

  LanguageDetectorOHOS::CreateTask(scope.GetScriptState(), resolver, options);
  test::RunPendingTasks();

  auto callback = fake_manager.fake().take_create_callback();
  ASSERT_TRUE(callback);
  auto detector = mojo::PendingRemote<mojom::blink::AILanguageDetector>();
  std::move(callback).Run(std::move(detector));
  test::RunPendingTasks();
  promise_tester.WaitUntilSettled();

  EXPECT_TRUE(promise_tester.IsRejected());
}

// Branch: expectedInputLanguages set with a supported language passes the
// GetBestFitLanguages check and the resolver is fulfilled on OnResult.
TEST(LanguageDetectorOHOSTest, CreateTaskWithSupportedExpectedLanguageResolves) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  MockAILanguageDetector mock_detector;
  ScopedFakeAIManager fake_manager(&scope);
  auto* resolver = MakeGarbageCollected<
      ScriptPromiseResolver<LanguageDetector>>(scope.GetScriptState());
  ScriptPromiseTester promise_tester(scope.GetScriptState(),
                                     resolver->Promise());
  auto* options = LanguageDetectorCreateOptions::Create();
  Vector<String> expected_languages({"en"});
  options->setExpectedInputLanguages(std::move(expected_languages));

  LanguageDetectorOHOS::CreateTask(scope.GetScriptState(), resolver, options);
  test::RunPendingTasks();
  auto callback = fake_manager.fake().take_create_callback();
  ASSERT_TRUE(callback);
  std::move(callback).Run(mock_detector.BindRemote());
  test::RunPendingTasks();
  promise_tester.WaitUntilSettled();

  EXPECT_TRUE(promise_tester.IsFulfilled());
}

// Branch: expectedInputLanguages set with an unsupported language makes
// GetBestFitLanguages return nullopt, so OnResult rejects the resolver.
TEST(LanguageDetectorOHOSTest, CreateTaskWithUnsupportedLanguageRejects) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  MockAILanguageDetector mock_detector;
  ScopedFakeAIManager fake_manager(&scope);
  auto* resolver = MakeGarbageCollected<
      ScriptPromiseResolver<LanguageDetector>>(scope.GetScriptState());
  ScriptPromiseTester promise_tester(scope.GetScriptState(),
                                     resolver->Promise());
  auto* options = LanguageDetectorCreateOptions::Create();
  Vector<String> expected_languages({"xx-pirate"});
  options->setExpectedInputLanguages(std::move(expected_languages));

  LanguageDetectorOHOS::CreateTask(scope.GetScriptState(), resolver, options);
  test::RunPendingTasks();
  auto callback = fake_manager.fake().take_create_callback();
  ASSERT_TRUE(callback);
  std::move(callback).Run(mock_detector.BindRemote());
  test::RunPendingTasks();
  promise_tester.WaitUntilSettled();

  EXPECT_TRUE(promise_tester.IsRejected());
}

// Branch: expectedInputLanguages set but empty skips the language check
// entirely, so OnResult still fulfills the promise.
TEST(LanguageDetectorOHOSTest, CreateTaskEmptyExpectedLanguagesSkipsCheck) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  MockAILanguageDetector mock_detector;
  ScopedFakeAIManager fake_manager(&scope);
  auto* resolver = MakeGarbageCollected<
      ScriptPromiseResolver<LanguageDetector>>(scope.GetScriptState());
  ScriptPromiseTester promise_tester(scope.GetScriptState(),
                                     resolver->Promise());
  auto* options = LanguageDetectorCreateOptions::Create();
  options->setExpectedInputLanguages(Vector<String>());

  LanguageDetectorOHOS::CreateTask(scope.GetScriptState(), resolver, options);
  test::RunPendingTasks();
  auto callback = fake_manager.fake().take_create_callback();
  ASSERT_TRUE(callback);
  std::move(callback).Run(mock_detector.BindRemote());
  test::RunPendingTasks();
  promise_tester.WaitUntilSettled();

  EXPECT_TRUE(promise_tester.IsFulfilled());
}

// Branch: options->hasMonitor() in the create task constructor. The monitor
// callback runs, OnResult performs the two download progress updates and
// the promise resolves with a LanguageDetector.
TEST(LanguageDetectorOHOSTest, CreateTaskWithMonitorResolves) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  MockAILanguageDetector mock_detector;
  ScopedFakeAIManager fake_manager(&scope);

  v8::Local<v8::Function> monitor_callback;
  {
    v8::Context::Scope context_scope(scope.GetContext());
    monitor_callback = v8::Function::New(
        scope.GetContext(),
        [](const v8::FunctionCallbackInfo<v8::Value>& info) {
          v8::Local<v8::Object> monitor_object = info[0].As<v8::Object>();
          CHECK(!monitor_object.IsEmpty());
          CHECK(monitor_object->IsObject());
        })
                            .ToLocalChecked();
  }
  auto* resolver = MakeGarbageCollected<
      ScriptPromiseResolver<LanguageDetector>>(scope.GetScriptState());
  ScriptPromiseTester tester(scope.GetScriptState(), resolver->Promise());
  auto* options = LanguageDetectorCreateOptions::Create();
  options->setMonitor(V8CreateMonitorCallback::Create(monitor_callback));

  LanguageDetectorOHOS::CreateTask(scope.GetScriptState(), resolver, options);
  test::RunPendingTasks();
  auto callback = fake_manager.fake().take_create_callback();
  ASSERT_TRUE(callback);
  std::move(callback).Run(mock_detector.BindRemote());
  test::RunPendingTasks();
  tester.WaitUntilSettled();

  EXPECT_TRUE(tester.IsFulfilled());
}

// Branch: the abort triggered by the second download progress update makes
// OnResult take the !GetResolver() early return at the second check.
TEST(LanguageDetectorOHOSTest,
     CreateTaskAbortDuringProgressRejectsCreatePromise) {
  test::TaskEnvironment task_environment;
  V8TestingScope scope;
  MockAILanguageDetector mock_detector;
  ScopedFakeAIManager fake_manager(&scope);

  // The shared abort controller lives on the global object so the event
  // handler can reach it while the create task still holds no reference.
  v8::Local<v8::Value> controller_value_or_object;
  {
    v8::Context::Scope context_scope(scope.GetContext());
    controller_value_or_object =
        v8::Script::Compile(scope.GetContext(),
                            v8::String::NewFromUtf8Literal(
                                scope.GetIsolate(),
                                "var abort_controller = new AbortController();"
                                "abort_controller"))
            .ToLocalChecked()
            ->Run(scope.GetContext())
            .ToLocalChecked();
    ASSERT_TRUE(controller_value_or_object->IsObject());
  }

  auto* resolver = MakeGarbageCollected<
      ScriptPromiseResolver<LanguageDetector>>(scope.GetScriptState());
  ScriptPromiseTester tester(scope.GetScriptState(), resolver->Promise());
  auto* options = LanguageDetectorCreateOptions::Create();

  // Retrieve the AbortController created in JS and pass its signal via the
  // options so the abort inside the progress listener rejects the create
  // promise through the AIContextObserver abort algorithm.
  AbortController* controller = nullptr;
  v8::Local<v8::Function> monitor_callback;
  {
    v8::Context::Scope context_scope(scope.GetContext());
    controller = V8AbortController::ToWrappable(scope.GetIsolate(),
                                                controller_value_or_object);
    DCHECK(controller);
    monitor_callback =
        v8::Function::New(
            scope.GetContext(),
            [](const v8::FunctionCallbackInfo<v8::Value>& info) {
              // The monitor is info[0]. The downloadprogress listener must
              // be registered on the monitor itself, because
              // CreateMonitor::OnDownloadProgressUpdate dispatches the
              // event on the monitor, not on the global object. Running a
              // plain script would bind `this` to the global proxy and the
              // listener would never fire.
              v8::Local<v8::Object> monitor_object = info[0].As<v8::Object>();
              CHECK(!monitor_object.IsEmpty());
              CHECK(monitor_object->IsObject());
              v8::Local<v8::Context> context =
                  info.GetIsolate()->GetCurrentContext();
              // The listener body is compiled as a script so it can reach
              // the global abort_controller created by the test.
              v8::Local<v8::Function> abort_on_progress =
                  v8::Script::Compile(context,
                                      v8::String::NewFromUtf8Literal(
                                          info.GetIsolate(),
                                          "(event) => {"
                                          "  if (event.loaded > 0) {"
                                          "    abort_controller.abort();"
                                          "  }"
                                          "}"))
                      .ToLocalChecked()
                      ->Run(context)
                      .ToLocalChecked()
                      .As<v8::Function>();
              v8::Local<v8::Function> add_event_listener =
                  monitor_object
                      ->Get(context,
                            v8::String::NewFromUtf8Literal(
                                info.GetIsolate(), "addEventListener"))
                      .ToLocalChecked()
                      .As<v8::Function>();
              v8::Local<v8::Value> args[] = {
                  v8::String::NewFromUtf8Literal(info.GetIsolate(),
                                                 "downloadprogress"),
                  abort_on_progress};
              add_event_listener
                  ->Call(context, monitor_object, 2, args)
                  .ToLocalChecked();
            })
            .ToLocalChecked();
  }
  options->setMonitor(V8CreateMonitorCallback::Create(monitor_callback));
  options->setSignal(controller->signal());

  LanguageDetectorOHOS::CreateTask(scope.GetScriptState(), resolver, options);
  test::RunPendingTasks();
  auto callback = fake_manager.fake().take_create_callback();
  ASSERT_TRUE(callback);
  std::move(callback).Run(mock_detector.BindRemote());
  test::RunPendingTasks();
  tester.WaitUntilSettled();

  EXPECT_TRUE(tester.IsRejected());
}

}  // namespace
}  // namespace blink
