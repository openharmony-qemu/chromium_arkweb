// Copyright (c) 2026 Huawei Device Co., Ltd. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Unit tests for the v2 OhosSpeechRecognitionEngine.
//
// The engine is a thin FSM between SpeechRecognizerImpl (via the Delegate
// interface) and ArktsSpeechRecognizerAdapter (via OhosSpeechListenerProxy).
// These tests exercise the engine against the REAL adapter singleton but
// never enter the adapter's Process loop: StartRecognition only *posts*
// Process to the dedicated worker, and the tests pre-mark the session as
// exited so the posted task takes the "aborted before start" drop path and
// never touches NAPI. Kit callbacks are simulated by driving the proxy the
// same way the adapter would (it forwards to the posted IO-thread handlers).

#include <gmock/gmock.h>
#include <gtest/gtest.h>

// clang-format off
// The headers below are parsed under #define private public (see the block
// before the ArkWeb includes). Every standard library header they can pull in
// must be parsed *before* that macro, or it leaks into libc++ internals.
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
// clang-format on

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/utf_string_conversions.h"
#include "base/synchronization/waitable_event.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/single_thread_task_runner.h"
#include "components/speech/audio_buffer.h"
#include "content/browser/speech/speech_recognition_engine.h"
#include "content/public/browser/speech_recognition_session_config.h"
#include "content/public/test/browser_task_environment.h"
#include "media/mojo/mojom/speech_recognition_error.mojom.h"

// Engine internals (engine_id_, the Handle*OnIO family, the result-hold
// flags) and the adapter's process-wide runtime cache are private and
// deliberately have no test-only accessors in the production classes; reach
// them the same way the adapter unit tests do. The warm fake env keeps the
// posted Process task off NAPI entirely (see StartWithoutPump).
// clang-format off
#define private public
#include "arkweb/ohos_adapter_ndk/arkts_adapter/arkts_speech_recognizer_adapter.h"
#include "arkweb/chromium_ext/content/browser/speech/ohos_speech_recognition_engine.h"
#undef private
// clang-format on

#include "arkweb/chromium_ext/content/browser/speech/ohos_speech_listener_proxy.h"

namespace content {
namespace {

using ::testing::_;
using ::testing::StrictMock;

// Matches a single-hypothesis result vector by transcript and finality.
MATCHER_P2(IsResult, expected_text, expected_provisional, "") {
  return arg.size() == 1u && arg[0]->hypotheses.size() == 1u &&
         arg[0]->hypotheses[0]->utterance ==
             base::UTF8ToUTF16(std::string(expected_text)) &&
         arg[0]->is_provisional == expected_provisional;
}

// Matches the finish()-flushed empty clause: one final result carrying no
// hypotheses (upstream then ends the session without a page-visible result).
MATCHER(IsHypothesisFreeFinal, "") {
  return arg.size() == 1u && arg[0]->hypotheses.empty() &&
         !arg[0]->is_provisional;
}

MATCHER_P(IsError, expected_code, "") {
  return arg.code == expected_code;
}

MATCHER_P2(IsErrorWithDetails, expected_code, expected_details, "") {
  return arg.code == expected_code && arg.details == expected_details;
}

class MockEngineDelegate : public SpeechRecognitionEngine::Delegate {
 public:
  MOCK_METHOD(void,
              OnSpeechRecognitionEngineResults,
              (const std::vector<media::mojom::WebSpeechRecognitionResultPtr>&),
              (override));
  MOCK_METHOD(void, OnSpeechRecognitionEngineEndOfUtterance, (), (override));
  MOCK_METHOD(void,
              OnSpeechRecognitionEngineError,
              (const media::mojom::SpeechRecognitionError&),
              (override));
};

SpeechRecognitionSessionConfig MakeConfig(const char* lang,
                                          bool continuous,
                                          bool interim) {
  SpeechRecognitionSessionConfig config;
  config.language = lang;
  config.continuous = continuous;
  config.interim_results = interim;
  return config;
}

AsrRecognitionResult MakeResult(const std::string& text, bool is_final) {
  AsrRecognitionResult result;
  result.text = text;
  result.isFinal = is_final;
  result.isLast = is_final;
  return result;
}

constexpr char kSid[] = "arkweb-asr-test";
// Fake runtime handle used only to satisfy the persistent-env check.
napi_env g_fake_env = reinterpret_cast<napi_env>(0x10);

}  // namespace

class OhosSpeechRecognitionEngineTest : public ::testing::Test {
 protected:
  OhosSpeechRecognitionEngineTest()
      : worker_entered_(base::WaitableEvent::ResetPolicy::AUTOMATIC,
                        base::WaitableEvent::InitialState::NOT_SIGNALED),
        worker_release_(base::WaitableEvent::ResetPolicy::AUTOMATIC,
                        base::WaitableEvent::InitialState::NOT_SIGNALED) {}

  // One TaskEnvironment for the whole suite. A per-test instance would tear
  // down the process-wide ThreadPoolInstance after every test, while the
  // engine caches its DEDICATED worker runner in a static: later tests would
  // post to a dead pool and BlockWorker() would wait forever.
  static content::BrowserTaskEnvironment& Env() {
    static base::NoDestructor<content::BrowserTaskEnvironment> env(
        base::test::TaskEnvironment::MainThreadType::IO);
    return *env;
  }

  void SetUp() override {
    // Materialize the shared environment before any engine is built: the
    // engine constructor resolves BrowserThread::IO through
    // BrowserTaskExecutor, which only exists once the environment is up.
    Env();
  }

  void TearDown() override {
    // Unpark the worker before pumping: RunUntilIdle() blocks on a park left
    // behind by a failing test.
    ReleaseWorker();
    // Drain any posted Process task while the fake runtime is still warm;
    // with the env cleared below, Process would reach the real napi symbol
    // (this binary links the adapter, not the napi mock).
    Env().RunUntilIdle();
    ResetEngine();
    // Drop the process-wide runtime/engine caches the tests warmed or
    // injected: they hold fake handles that own no resources.
    {
      std::lock_guard<std::mutex> lck(Adapter().mtx_);
      Adapter().persistent_env_ = nullptr;
      Adapter().persistent_engine_ref_ = nullptr;
      Adapter().engine_creating_ = false;
    }
    Env().RunUntilIdle();
  }

  static ArktsSpeechRecognizerAdapter& Adapter() {
    return ArktsSpeechRecognizerAdapter::GetInstance();
  }

  // Destroys the engine and drops the CANCELLING/exit entries its destructor
  // writes, so the adapter singleton stays clean across tests.
  void ResetEngine() {
    if (!engine_) {
      return;
    }
    const int id = engine_->engine_id_;
    engine_.reset();
    Adapter().EraseNweb(id);
  }

  void NewEngine(const char* lang = "zh-CN",
                 bool continuous = false,
                 bool interim = true) {
    ResetEngine();
    engine_ = std::make_unique<OhosSpeechRecognitionEngine>(
        MakeConfig(lang, continuous, interim));
    engine_->set_delegate(&delegate_);
  }

  int Id() { return engine_->engine_id_; }

  // The listener proxy the engine would hand to the adapter. Built exactly
  // like StartRecognition() builds it so tests exercise the real
  // post-to-IO-thread + WeakPtr path.
  std::shared_ptr<AsrListener> MakeProxy() {
    return std::make_shared<OhosSpeechListenerProxy>(
        engine_->io_runner_, engine_->weak_factory_.GetWeakPtr());
  }

  // StartRecognition without NAPI: a posted Process task first checks the
  // persistent runtime, so warm it with a fake env (EnsurePersistentEnv then
  // returns early and napi_create_ark_runtime is never called) and pre-mark
  // the session as exited so the task is dropped at its "aborted before
  // start" check. No other NAPI entry point is reachable before that check.
  void StartWithoutPump() {
    {
      std::lock_guard<std::mutex> lck(Adapter().mtx_);
      Adapter().persistent_env_ = g_fake_env;
    }
    Adapter().Exit(Id());
    engine_->StartRecognition();
  }

  // Parks the dedicated Ark worker on a gate task so a test can observe the
  // engine's synchronous side effects while the posted Process task stays
  // queued behind the gate. Calling RunUntilIdle() while the gate is held
  // would block, so every BlockWorker() must be paired with ReleaseWorker().
  void BlockWorker() {
    OhosSpeechRecognitionEngine::WorkerTaskRunner()->PostTask(
        FROM_HERE,
        base::BindOnce(
            [](base::WaitableEvent* entered, base::WaitableEvent* release) {
              entered->Signal();
              release->Wait();
            },
            base::Unretained(&worker_entered_),
            base::Unretained(&worker_release_)));
    worker_entered_.Wait();
  }

  void ReleaseWorker() { worker_release_.Signal(); }

  base::WaitableEvent worker_entered_;
  base::WaitableEvent worker_release_;
  StrictMock<MockEngineDelegate> delegate_;
  std::unique_ptr<OhosSpeechRecognitionEngine> engine_;
};

// --- Language normalization (ASR-006: the offline kit is zh-CN only) ---

TEST_F(OhosSpeechRecognitionEngineTest, Lang_001_EmptyDefaultsToZhCn) {
  NewEngine("");
  EXPECT_EQ(engine_->lang_, "zh-CN");
}

TEST_F(OhosSpeechRecognitionEngineTest, Lang_002_AliasesFoldToZhCn) {
  NewEngine("zh");
  EXPECT_EQ(engine_->lang_, "zh-CN");
  NewEngine("ZH-Hans");  // normalized case-insensitively
  EXPECT_EQ(engine_->lang_, "zh-CN");
}

TEST_F(OhosSpeechRecognitionEngineTest, Lang_003_UnknownLangKeptVerbatim) {
  NewEngine("zh-TW");  // Traditional Chinese has no offline model
  EXPECT_EQ(engine_->lang_, "zh-TW");
  NewEngine("en-US");
  EXPECT_EQ(engine_->lang_, "en-US");
}

TEST_F(OhosSpeechRecognitionEngineTest, Config_001_MirrorsSessionConfig) {
  // continuous is only forwarded to the session config upstream; the engine
  // itself persists interim_results (final-results-only filtering) and lang.
  NewEngine("zh-CN", /*continuous=*/true, /*interim=*/false);
  EXPECT_FALSE(engine_->interim_results_);
  EXPECT_EQ(engine_->lang_, "zh-CN");
}

// --- StartRecognition ---

TEST_F(OhosSpeechRecognitionEngineTest,
       StartRecognition_001_UnsupportedLangFailsWithoutSideEffects) {
  NewEngine("en-US");
  EXPECT_CALL(
      delegate_,
      OnSpeechRecognitionEngineError(IsError(
          media::mojom::SpeechRecognitionErrorCode::kLanguageNotSupported)))
      .Times(1);

  engine_->StartRecognition();
  // The session must not be registered and nothing must be posted.
  EXPECT_EQ(Adapter().GetListener(Id()), nullptr);
  Env().RunUntilIdle();

  ResetEngine();
}

TEST_F(OhosSpeechRecognitionEngineTest,
       StartRecognition_002_SupportedLangRegistersAndResetsFlags) {
  NewEngine("zh-CN");
  engine_->got_result_ = true;  // stale flags from a previous recognition
  // Park the worker first: otherwise the posted Process task may erase the
  // registration before the synchronous assertions below run.
  BlockWorker();

  StartWithoutPump();
  EXPECT_NE(Adapter().GetListener(Id()), nullptr);  // synchronous registration
  EXPECT_FALSE(engine_->got_result_);  // start-of-session state was reset

  // The worker drops the pre-aborted task and cleans the registration.
  ReleaseWorker();
  Env().RunUntilIdle();
  EXPECT_EQ(Adapter().GetListener(Id()), nullptr);
  EXPECT_EQ(Adapter().GetState(Id()), AsrState::NONE);
}

// --- Result delivery through the proxy (posted to the IO thread) ---

TEST_F(OhosSpeechRecognitionEngineTest,
       HandleResult_001_InterimDeliveredWhenEnabled) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);
  auto proxy = MakeProxy();

  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineResults(IsResult("hel", true)))
      .Times(1);
  proxy->OnResult(kSid, MakeResult("hel", /*is_final=*/false));
  Env().RunUntilIdle();
}

TEST_F(OhosSpeechRecognitionEngineTest,
       HandleResult_002_InterimDroppedWhenDisabled) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/false);
  auto proxy = MakeProxy();

  // No results expected: Blink does not filter provisional results and
  // upstream DCHECKs when one arrives in WAITING_FINAL_RESULT.
  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineResults(_)).Times(0);
  proxy->OnResult(kSid, MakeResult("hel", /*is_final=*/false));
  Env().RunUntilIdle();
}

TEST_F(OhosSpeechRecognitionEngineTest,
       HandleResult_003_FinalDeliveredImmediatelyNonContinuous) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);
  auto proxy = MakeProxy();

  // Non-continuous final while still RECOGNIZING: the engine delivers it
  // right away (no hold buffer, no utterance-end signal — the kit session
  // runs until the kit's own finish/complete ends it).
  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineEndOfUtterance()).Times(0);
  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineResults(IsResult("hello", false)))
      .Times(1);
  proxy->OnResult(kSid, MakeResult("hello", /*is_final=*/true));
  Env().RunUntilIdle();

  // A second final is likewise delivered, not coalesced.
  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineResults(IsResult("hello world", false)))
      .Times(1);
  proxy->OnResult(kSid, MakeResult("hello world", /*is_final=*/true));
  Env().RunUntilIdle();

  // stop(): the adapter transitions to FINISHING regardless.
  engine_->AudioChunksEnded();
  Env().RunUntilIdle();
  EXPECT_EQ(Adapter().GetState(Id()), AsrState::FINISHING);
}

TEST_F(OhosSpeechRecognitionEngineTest,
       HandleResult_004_FinalImmediateWhenContinuous) {
  NewEngine("zh-CN", /*continuous=*/true, /*interim=*/true);
  auto proxy = MakeProxy();

  // Continuous sessions treat a final as the end of one clause only: no
  // utterance-end hold, delivered right away.
  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineEndOfUtterance()).Times(0);
  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineResults(IsResult("clause", false)))
      .Times(1);
  proxy->OnResult(kSid, MakeResult("clause", /*is_final=*/true));
  Env().RunUntilIdle();
}

TEST_F(OhosSpeechRecognitionEngineTest,
       HandleResult_005_EmptyFinalNoPriorResultGivesEmptyFinal) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);
  auto proxy = MakeProxy();

  // Chrome parity: stop() without speaking dispatches one empty final.
  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineResults(IsResult("", false)))
      .Times(1);
  proxy->OnResult(kSid, MakeResult("", /*is_final=*/true));
  Env().RunUntilIdle();
}

TEST_F(OhosSpeechRecognitionEngineTest,
       HandleResult_006_EmptyFinalAfterResultHasNoHypotheses) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);
  auto proxy = MakeProxy();

  // The final is delivered right away; there is no utterance-end signal.
  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineEndOfUtterance()).Times(0);
  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineResults(IsResult("hello", false)))
      .Times(1);
  proxy->OnResult(kSid, MakeResult("hello", /*is_final=*/true));
  Env().RunUntilIdle();

  engine_->AudioChunksEnded();
  Env().RunUntilIdle();

  // The kit flushes an empty trailing clause on finish(): it arrives as a
  // final with no hypotheses (upstream ends the session without a
  // page-visible result).
  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineResults(IsHypothesisFreeFinal()))
      .Times(1);
  proxy->OnResult(kSid, MakeResult("", /*is_final=*/true));
  Env().RunUntilIdle();
}

TEST_F(OhosSpeechRecognitionEngineTest,
       HandleResult_007_EmptyFinalDoesNotClobberHeldFinal) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);
  auto proxy = MakeProxy();

  // The real text was already delivered and no utterance-end is signalled.
  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineEndOfUtterance()).Times(0);
  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineResults(IsResult("hello", false)))
      .Times(1);
  proxy->OnResult(kSid, MakeResult("hello", /*is_final=*/true));
  Env().RunUntilIdle();

  // The kit reports an empty final after the real text reached the page: it
  // still dispatches (a hypothesis-free final upstream ends the session
  // without a page-visible result) and never clobbers the delivered text.
  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineResults(IsHypothesisFreeFinal()))
      .Times(1);
  proxy->OnResult(kSid, MakeResult("", /*is_final=*/true));
  Env().RunUntilIdle();

  engine_->AudioChunksEnded();
  Env().RunUntilIdle();
  EXPECT_EQ(Adapter().GetState(Id()), AsrState::FINISHING);
}

TEST_F(OhosSpeechRecognitionEngineTest,
       HandleResult_008_FinalAfterStopDeliveredImmediately) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);
  auto proxy = MakeProxy();

  // stop() with nothing held: the FSM is already in WAITING_FINAL_RESULT.
  engine_->AudioChunksEnded();
  Env().RunUntilIdle();

  // A final arriving now is delivered at once, without holding it back and
  // without asking for a second utterance end.
  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineEndOfUtterance()).Times(0);
  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineResults(IsResult("late", false)))
      .Times(1);
  proxy->OnResult(kSid, MakeResult("late", /*is_final=*/true));
  Env().RunUntilIdle();
}

TEST_F(OhosSpeechRecognitionEngineTest,
       AudioChunksEnded_001_NoPendingFinalDeliversNothing) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);

  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineResults(_)).Times(0);
  engine_->AudioChunksEnded();
  Env().RunUntilIdle();
  EXPECT_EQ(Adapter().GetState(Id()), AsrState::FINISHING);
}

// --- Completion + error mapping ---

TEST_F(OhosSpeechRecognitionEngineTest,
       HandleComplete_001_PendingFinalFlushedThenNormalEnd) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);
  auto proxy = MakeProxy();

  // The final is delivered right away; there is no utterance-end signal.
  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineEndOfUtterance()).Times(0);
  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineResults(IsResult("hello", false)))
      .Times(1);
  proxy->OnResult(kSid, MakeResult("hello", /*is_final=*/true));
  Env().RunUntilIdle();

  // Kit-initiated completion after the result reached the page: got_result_
  // made it a normal end (kNone fires onend only).
  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineError(IsError(
                             media::mojom::SpeechRecognitionErrorCode::kNone)))
      .Times(1);
  proxy->OnComplete(kSid);
  Env().RunUntilIdle();
}

TEST_F(OhosSpeechRecognitionEngineTest,
       HandleComplete_002_NoResultMapsToNoMatch) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);
  auto proxy = MakeProxy();

  // No result at all in the session: fire onerror(kNoMatch) + onend.
  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineResults(_)).Times(0);
  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineError(
                  IsError(media::mojom::SpeechRecognitionErrorCode::kNoMatch)))
      .Times(1);
  proxy->OnComplete(kSid);
  Env().RunUntilIdle();
}

TEST_F(OhosSpeechRecognitionEngineTest, HandleError_001_MapsKitErrors) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);
  auto proxy = MakeProxy();

  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineError(IsErrorWithDetails(
                             media::mojom::SpeechRecognitionErrorCode::kAborted,
                             media::mojom::SpeechAudioErrorDetails::kNone)))
      .Times(1);
  proxy->OnError(kSid, AsrWebError::kAborted);
  Env().RunUntilIdle();

  // A permission failure is the only error carrying microphone details.
  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineError(IsErrorWithDetails(
                  media::mojom::SpeechRecognitionErrorCode::kNotAllowed,
                  media::mojom::SpeechAudioErrorDetails::kNoMic)))
      .Times(1);
  proxy->OnError(kSid, AsrWebError::kNotAllowed);
  Env().RunUntilIdle();

  EXPECT_CALL(delegate_,
              OnSpeechRecognitionEngineError(IsErrorWithDetails(
                  media::mojom::SpeechRecognitionErrorCode::kServiceNotAllowed,
                  media::mojom::SpeechAudioErrorDetails::kNone)))
      .Times(1);
  proxy->OnError(kSid, AsrWebError::kServiceNotAllowed);
  Env().RunUntilIdle();
}

TEST_F(OhosSpeechRecognitionEngineTest, HandleError_002_MapsEveryKitError) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);
  auto proxy = MakeProxy();

  struct ErrorCase {
    AsrWebError error;
    media::mojom::SpeechRecognitionErrorCode code;
    media::mojom::SpeechAudioErrorDetails details;
  };
  const ErrorCase kCases[] = {
      {AsrWebError::kNone, media::mojom::SpeechRecognitionErrorCode::kNone,
       media::mojom::SpeechAudioErrorDetails::kNone},
      {AsrWebError::kAborted,
       media::mojom::SpeechRecognitionErrorCode::kAborted,
       media::mojom::SpeechAudioErrorDetails::kNone},
      {AsrWebError::kAudioCapture,
       media::mojom::SpeechRecognitionErrorCode::kAudioCapture,
       media::mojom::SpeechAudioErrorDetails::kNone},
      {AsrWebError::kNetwork,
       media::mojom::SpeechRecognitionErrorCode::kNetwork,
       media::mojom::SpeechAudioErrorDetails::kNone},
      {AsrWebError::kNotAllowed,
       media::mojom::SpeechRecognitionErrorCode::kNotAllowed,
       media::mojom::SpeechAudioErrorDetails::kNoMic},
      {AsrWebError::kServiceNotAllowed,
       media::mojom::SpeechRecognitionErrorCode::kServiceNotAllowed,
       media::mojom::SpeechAudioErrorDetails::kNone},
      {AsrWebError::kLanguageNotSupported,
       media::mojom::SpeechRecognitionErrorCode::kLanguageNotSupported,
       media::mojom::SpeechAudioErrorDetails::kNone},
      {AsrWebError::kNoMatch,
       media::mojom::SpeechRecognitionErrorCode::kNoMatch,
       media::mojom::SpeechAudioErrorDetails::kNone},
      {AsrWebError::kNoSpeech,
       media::mojom::SpeechRecognitionErrorCode::kNoSpeech,
       media::mojom::SpeechAudioErrorDetails::kNone},
  };

  for (const ErrorCase& error_case : kCases) {
    EXPECT_CALL(delegate_, OnSpeechRecognitionEngineError(IsErrorWithDetails(
                               error_case.code, error_case.details)))
        .Times(1);
    proxy->OnError(kSid, error_case.error);
    Env().RunUntilIdle();
  }
}

TEST_F(OhosSpeechRecognitionEngineTest,
       HandleStartAndEvent_001_NoDelegateInteraction) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);
  auto proxy = MakeProxy();

  // OnStart/OnEvent are log-only (the kit's vadEnd is deliberately dropped,
  // the local endpointer owns utterance-end detection).
  proxy->OnStart(kSid);
  proxy->OnEvent(kSid, 4);
  Env().RunUntilIdle();
}

// --- Engine <-> adapter contract ---

TEST_F(OhosSpeechRecognitionEngineTest,
       TakeAudioChunk_001_ForwardsToAdapterBuffer) {
  NewEngine("zh-CN");
  uint8_t pcm[640] = {0};
  // AudioChunk has a private destructor (ref-counted only), so it cannot live
  // on the stack.
  scoped_refptr<AudioChunk> chunk = base::MakeRefCounted<AudioChunk>(
      pcm, sizeof(pcm), /*bytes_per_sample=*/2);
  engine_->TakeAudioChunk(*chunk);
  std::vector<uint8_t> drained;
  EXPECT_TRUE(Adapter().TakeAudioChunk(Id(), &drained));
  EXPECT_EQ(drained.size(), 640u);
  drained.clear();

  // An empty chunk is a no-op: nothing newly enqueued, so nothing to drain.
  scoped_refptr<AudioChunk> empty = base::MakeRefCounted<AudioChunk>(
      static_cast<size_t>(0), /*bytes_per_sample=*/2);
  engine_->TakeAudioChunk(*empty);
  EXPECT_FALSE(Adapter().TakeAudioChunk(Id(), &drained));
  EXPECT_TRUE(drained.empty());
}

TEST_F(OhosSpeechRecognitionEngineTest, EndRecognition_001_SetsCancelling) {
  NewEngine("zh-CN");
  engine_->EndRecognition();
  EXPECT_EQ(Adapter().GetState(Id()), AsrState::CANCELLING);
}

TEST_F(OhosSpeechRecognitionEngineTest, ChunkDuration_001_20Ms) {
  NewEngine("zh-CN");
  EXPECT_EQ(engine_->GetDesiredAudioChunkDurationMs(), 20);
}

TEST_F(OhosSpeechRecognitionEngineTest, Context_001_UpdateRecognitionContext) {
  NewEngine("zh-CN");
  media::SpeechRecognitionRecognitionContext context;
  engine_->UpdateRecognitionContext(context);  // no-op, must not crash.
}

// --- Lifetime: the r10 proxy + WeakPtr contract ---

TEST_F(OhosSpeechRecognitionEngineTest,
       Destructor_001_InFlightCallbacksDroppedAndAdapterTeardown) {
  NewEngine("zh-CN", /*continuous=*/false, /*interim=*/true);
  int id = Id();
  // Keep the proxy alive past the engine, exactly like an in-flight adapter
  // callback does (the adapter hands out shared_ptr copies).
  auto proxy = MakeProxy();

  engine_.reset();

  // Destructor contract: listener unregistered, session marked for cancel.
  EXPECT_EQ(Adapter().GetListener(id), nullptr);
  EXPECT_EQ(Adapter().GetState(id), AsrState::CANCELLING);
  EXPECT_TRUE(Adapter().IsExit(id));

  // Late callbacks only carry a dead WeakPtr: no delegate dispatch, no UAF.
  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineResults(_)).Times(0);
  EXPECT_CALL(delegate_, OnSpeechRecognitionEngineError(_)).Times(0);
  proxy->OnResult(kSid, MakeResult("late", /*is_final=*/true));
  proxy->OnComplete(kSid);
  proxy->OnError(kSid, AsrWebError::kAborted);
  Env().RunUntilIdle();

  Adapter().EraseNweb(id);
}

TEST_F(OhosSpeechRecognitionEngineTest,
       Destructor_002_StartedSessionTearsDownCleanly) {
  NewEngine("zh-CN");
  // Park the worker so the queued Process task cannot erase the session
  // state between the destructor and the assertions below.
  BlockWorker();
  StartWithoutPump();
  int id = Id();
  EXPECT_NE(Adapter().GetListener(id), nullptr);

  engine_.reset();

  // Destructor contract: listener unregistered, session marked for cancel.
  EXPECT_EQ(Adapter().GetListener(id), nullptr);
  EXPECT_EQ(Adapter().GetState(id), AsrState::CANCELLING);
  EXPECT_TRUE(Adapter().IsExit(id));

  // The queued Process task takes the aborted-before-start path and drops the
  // remaining per-session entries.
  ReleaseWorker();
  Env().RunUntilIdle();
  EXPECT_EQ(Adapter().GetState(id), AsrState::NONE);
  Adapter().EraseNweb(id);
}

}  // namespace content
