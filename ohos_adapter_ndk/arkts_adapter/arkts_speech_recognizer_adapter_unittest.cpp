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

#include <bundle/native_interface_bundle.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "arkweb/build/features/features.h"
#if BUILDFLAG(ARKWEB_TEST)

#include "../mock_ndk_api/include/mock_napi_api.h"
#include "../mock_ndk_api/include/mock_ndk_api.h"

// The cached runtime/engine handles are private and deliberately have no
// test-only accessor in the production class; reach them the same way the
// other adapter unit tests do.
#define private public
#include "arkts_speech_recognizer_adapter.h"
#undef private

// OH_NativeBundle_GetMainElementName is already defined by the TTS unittest
// and wrapped (-Wl,--wrap) via mock_ndk_api; share the OhosInterfaceMock
// path instead of defining the symbol again (duplicate symbol at link).
using namespace testing;
namespace OHOS {
namespace NWeb {

// Bundle identity returned by the mocked OH_NativeBundle_GetMainElementName.
OH_NativeBundle_ElementName MockAsrBundleName(char* bundle) {
  OH_NativeBundle_ElementName name = {};
  name.abilityName = const_cast<char*>("asr");
  name.bundleName = bundle;
  name.moduleName = const_cast<char*>("asr");
  return name;
}

// Records AsrListener callbacks for verification.
class RecordingListener : public AsrListener {
 public:
  std::string last_session;
  AsrRecognitionResult last_result;
  AsrWebError last_error = AsrWebError::kNone;
  int result_count = 0;
  int complete_count = 0;
  int error_count = 0;
  int start_count = 0;

  void OnStart(const std::string& s) override {
    start_count++;
    last_session = s;
  }
  void OnResult(const std::string& s, const AsrRecognitionResult& r) override {
    result_count++;
    last_session = s;
    last_result = r;
  }
  void OnComplete(const std::string& s) override {
    complete_count++;
    last_session = s;
  }
  void OnError(const std::string& s, AsrWebError e) override {
    error_count++;
    last_session = s;
    last_error = e;
  }
};

class ArktsSpeechRecognizerAdapterTest : public testing::Test {
 protected:
  void SetUp() override {
    g_MockNapiFunctions = new MockNapiFunctions();
    // Default: the cached Ark runtime comes up. Individual tests can override
    // with a newer expectation (gmock picks the most recently declared one).
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
        .Times(AnyNumber())
        .WillRepeatedly(DoAll(SetArgPointee<0>(TEST_ENV), Return(napi_ok)));
  }
  void TearDown() override {
    auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
    adapter.EraseNweb(TEST_NWEB);
    // Drop the cached runtime/engine handles so tests don't leak state into
    // each other (the tests inject fake napi values that own no resources).
    {
      std::lock_guard<std::mutex> lck(adapter.mtx_);
      adapter.persistent_env_ = nullptr;
      adapter.persistent_engine_ref_ = nullptr;
      adapter.engine_creating_ = false;
    }
    delete g_MockNapiFunctions;
    g_MockNapiFunctions = nullptr;
  }
  const int TEST_NWEB = 2001;
  napi_env TEST_ENV = reinterpret_cast<napi_env>(0x10);
  napi_value TEST_ENGINE = reinterpret_cast<napi_value>(0x20);

  // Make the common NAPI calls succeed so StartListening can set up routing.
  void AllowNapiObjectOps() {
    EXPECT_CALL(*g_MockNapiFunctions, napi_get_named_property(_, _, _, _))
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_object(_, _))
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_set_named_property(_, _, _, _))
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_string_utf8(_, _, _, _))
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_int32(_, _, _))
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(_, _, _, _, _, _))
        .WillRepeatedly(Return(napi_ok));
  }

  // Per-tick handle scope + event pump used by the Process loop.
  void AllowProcessLoop() {
    EXPECT_CALL(*g_MockNapiFunctions, napi_open_handle_scope(_, _))
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_close_handle_scope(_, _))
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_run_event_loop(_, _))
        .WillRepeatedly(Return(napi_ok));
  }

  // Drive a cached engine through ENGINE_OK -> LISTENER -> LISTENING.
  void AllowEngineFlow() {
    AllowNapiObjectOps();
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_object(_, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(TEST_ENGINE), Return(napi_ok)));
    EXPECT_CALL(*g_MockNapiFunctions, napi_define_properties(_, _, _, _))
        .WillRepeatedly(Return(napi_ok));
  }
};

// --- Singleton ---

TEST_F(ArktsSpeechRecognizerAdapterTest, GetInstance_001_Singleton) {
  auto& a = ArktsSpeechRecognizerAdapter::GetInstance();
  auto& b = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_EQ(&a, &b);
}

// --- State machine (pure logic) ---

TEST_F(ArktsSpeechRecognizerAdapterTest, TransitionToAndGetState_001) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  adapter.TransitionTo(TEST_NWEB, AsrState::LISTENING);
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::LISTENING);
  adapter.TransitionTo(TEST_NWEB, AsrState::FINISHING);
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::FINISHING);
}

TEST_F(ArktsSpeechRecognizerAdapterTest, TransitionFrom_001_CompareAndSet) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  adapter.TransitionTo(TEST_NWEB, AsrState::LISTENER);

  // A late transition overwrites whatever state the session is in.
  adapter.TransitionTo(TEST_NWEB, AsrState::LISTENING);
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::LISTENING);

  // TransitionTo on an unknown id creates the entry; unknown ids read NONE
  // only when never touched (verified in GetState_001 below).
  adapter.TransitionTo(9999, AsrState::LISTENING);
  EXPECT_EQ(adapter.GetState(9999), AsrState::LISTENING);
  adapter.EraseNweb(9999);
  EXPECT_EQ(adapter.GetState(9999), AsrState::NONE);
}

TEST_F(ArktsSpeechRecognizerAdapterTest, GetBundleName_001_NullFields) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  auto& bundleMock = MockNdkApi::OhosInterfaceMock::GetInstance();
  MockNdkApi::OhosInterfaceMock::bNativeBundleGetMainElementName = true;
  char bundle[] = "asr";
  EXPECT_CALL(bundleMock, OH_NativeBundle_GetMainElementName())
      .WillRepeatedly(Return(MockAsrBundleName(bundle)));
  EXPECT_EQ(adapter.GetBundleName(), "asr/asr");
  MockNdkApi::OhosInterfaceMock::bNativeBundleGetMainElementName = false;
  testing::Mock::VerifyAndClearExpectations(&bundleMock);
}

TEST_F(ArktsSpeechRecognizerAdapterTest, GetState_001_UnknownNwebIsNone) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_EQ(adapter.GetState(TEST_NWEB + 999), AsrState::NONE);
}

TEST_F(ArktsSpeechRecognizerAdapterTest, ExitAndIsExit_001) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  adapter.Exit(TEST_NWEB);
  EXPECT_TRUE(adapter.IsExit(TEST_NWEB));
  // Unknown nweb defaults to "exited" so a never-started loop cannot spin.
  EXPECT_TRUE(adapter.IsExit(TEST_NWEB + 999));
}

// --- Audio chunking (DA-001: writeAudio must be 640B) ---

TEST_F(ArktsSpeechRecognizerAdapterTest, AudioChunking_001_640BChunks) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  // 1000 bytes -> one 640B chunk, then remainder (360B) is < 640 -> false.
  std::vector<uint8_t> pcm(1000, 0xAB);
  adapter.EnqueueAudio(TEST_NWEB, pcm.data(), pcm.size());

  std::vector<uint8_t> chunk;
  ASSERT_TRUE(adapter.TakeAudioChunk(TEST_NWEB, &chunk));
  EXPECT_EQ(chunk.size(), 640u);
  EXPECT_EQ(chunk.front(), 0xAB);

  EXPECT_FALSE(adapter.TakeAudioChunk(TEST_NWEB, &chunk));  // 360 < 640
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       AudioChunking_002_AccumulateAcrossEnqueues) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  std::vector<uint8_t> a(400, 1);  // 800 total
  std::vector<uint8_t> b(400, 2);
  adapter.EnqueueAudio(TEST_NWEB, a.data(), a.size());
  // 400 < 640 -> not enough yet
  std::vector<uint8_t> chunk;
  EXPECT_FALSE(adapter.TakeAudioChunk(TEST_NWEB, &chunk));
  adapter.EnqueueAudio(TEST_NWEB, b.data(), b.size());
  ASSERT_TRUE(adapter.TakeAudioChunk(TEST_NWEB, &chunk));
  EXPECT_EQ(chunk.size(), 640u);
}

TEST_F(ArktsSpeechRecognizerAdapterTest, EnqueueAudio_001_NullAndEmptyNoOp) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  adapter.EnqueueAudio(TEST_NWEB, nullptr, 100);  // must not crash
  std::vector<uint8_t> chunk;
  EXPECT_FALSE(adapter.TakeAudioChunk(TEST_NWEB, &chunk));
}

// --- Kit wrapper failure paths (mock-driven) ---

TEST_F(ArktsSpeechRecognizerAdapterTest, CreateEngine_001_LoadModuleFails) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_CALL(
      *g_MockNapiFunctions,
      napi_load_module_with_info(_, StrEq("@hms.ai.speechRecognizer"), _, _))
      .WillOnce(Return(napi_invalid_arg));
  EXPECT_EQ(adapter.CreateEngine(TEST_ENV, TEST_NWEB, "zh-CN"), nullptr);
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       CreateEngine_002_GetCreateEngineFails) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(_, _, _, _))
      .WillOnce(DoAll(SetArgPointee<3>(TEST_ENGINE), Return(napi_ok)));
  EXPECT_CALL(*g_MockNapiFunctions,
              napi_get_named_property(_, TEST_ENGINE, StrEq("createEngine"), _))
      .WillOnce(Return(napi_invalid_arg));
  EXPECT_EQ(adapter.CreateEngine(TEST_ENV, TEST_NWEB, "zh-CN"), nullptr);
}

TEST_F(ArktsSpeechRecognizerAdapterTest, SetListener_001_NullEngine) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_EQ(adapter.SetListener(TEST_ENV, nullptr, TEST_NWEB), nullptr);
}

TEST_F(ArktsSpeechRecognizerAdapterTest, StartListening_001_NullEngine) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_FALSE(adapter.StartListening(TEST_ENV, nullptr, TEST_NWEB, "sid",
                                      AsrAudioInfo{}));
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       StartListening_002_GetNamedPropertyFails) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_CALL(
      *g_MockNapiFunctions,
      napi_get_named_property(_, TEST_ENGINE, StrEq("startListening"), _))
      .WillOnce(Return(napi_invalid_arg));
  EXPECT_FALSE(adapter.StartListening(TEST_ENV, TEST_ENGINE, TEST_NWEB, "sid",
                                      AsrAudioInfo{}));
}

TEST_F(ArktsSpeechRecognizerAdapterTest, WriteAudio_001_NullEngine) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  uint8_t buf[640] = {0};
  EXPECT_FALSE(adapter.WriteAudio(TEST_ENV, nullptr, "sid", buf, sizeof(buf)));
}

TEST_F(ArktsSpeechRecognizerAdapterTest, WriteAudio_002_ArraybufferFails) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_CALL(*g_MockNapiFunctions,
              napi_get_named_property(_, TEST_ENGINE, StrEq("writeAudio"), _))
      .WillOnce(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_string_utf8(_, _, _, _))
      .WillOnce(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_arraybuffer(_, _, _, _))
      .WillOnce(Return(napi_generic_failure));
  uint8_t buf[640] = {0};
  EXPECT_FALSE(
      adapter.WriteAudio(TEST_ENV, TEST_ENGINE, "sid", buf, sizeof(buf)));
}

TEST_F(ArktsSpeechRecognizerAdapterTest, Finish_001_NullEngine) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_FALSE(adapter.Finish(TEST_ENV, nullptr, "sid"));
}

TEST_F(ArktsSpeechRecognizerAdapterTest, Cancel_001_NullEngine) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_FALSE(adapter.Cancel(TEST_ENV, nullptr, "sid"));
}

// --- Listener routing + error mapping (DA-003) via InvokeOnXxx ---

TEST_F(ArktsSpeechRecognizerAdapterTest, InvokeOnResult_001_RoutesToListener) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  AllowNapiObjectOps();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  ASSERT_TRUE(adapter.StartListening(TEST_ENV, TEST_ENGINE, TEST_NWEB, "sid1",
                                     AsrAudioInfo{}));

  AsrRecognitionResult result{"你好", true, false};
  adapter.InvokeOnResult("sid1", result);
  EXPECT_EQ(listener->result_count, 1);
  EXPECT_EQ(listener->last_session, "sid1");
  EXPECT_EQ(listener->last_result.text, "你好");
  EXPECT_TRUE(listener->last_result.isFinal);
}

TEST_F(ArktsSpeechRecognizerAdapterTest, InvokeOnError_001_MapsKitCodes) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  AllowNapiObjectOps();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  ASSERT_TRUE(adapter.StartListening(TEST_ENV, TEST_ENGINE, TEST_NWEB, "sid2",
                                     AsrAudioInfo{}));

  adapter.InvokeOnError("sid2", 1002200012);
  EXPECT_EQ(listener->last_error, AsrWebError::kNotAllowed);

  adapter.InvokeOnError("sid2", 1002200006);
  EXPECT_EQ(listener->last_error, AsrWebError::kServiceNotAllowed);

  adapter.InvokeOnError("sid2", 1002200001);
  EXPECT_EQ(listener->last_error, AsrWebError::kServiceNotAllowed);

  adapter.InvokeOnError("sid2", 1002200009);
  EXPECT_EQ(listener->last_error, AsrWebError::kNetwork);

  adapter.InvokeOnError("sid2", 401);
  EXPECT_EQ(listener->last_error, AsrWebError::kNetwork);

  EXPECT_EQ(listener->error_count, 5);
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       InvokeOnComplete_001_RoutesToListener) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  AllowNapiObjectOps();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  ASSERT_TRUE(adapter.StartListening(TEST_ENV, TEST_ENGINE, TEST_NWEB, "sid3",
                                     AsrAudioInfo{}));
  // Process ENTER would initialize exit_[nweb]=false; simulate that here so
  // the assertions below can observe InvokeOnComplete mutating (or not) an
  // existing entry rather than the missing-key default (IsExit defaults to
  // true for unknown nweb).
  {
    std::lock_guard<std::mutex> lck(adapter.mtx_);
    adapter.exit_[TEST_NWEB] = false;
  }

  EXPECT_FALSE(adapter.IsExit(TEST_NWEB));
  adapter.InvokeOnComplete("sid3");
  EXPECT_EQ(listener->complete_count, 1);
  // InvokeOnComplete does not set exit_ — the engine layer drives the Process
  // loop lifecycle via EndRecognition/Exit. Setting it here would skip the
  // CANCELLING branch and leak the kit session.
  EXPECT_FALSE(adapter.IsExit(TEST_NWEB));
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       InvokeOnComplete_002_KitInitiatedCompletionForwards) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  AllowNapiObjectOps();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  // A kit-initiated completion in LISTENING state is forwarded to the engine,
  // which fires the terminal onend event. One recognition is one kit session;
  // there is no adapter-side auto-restart.
  adapter.TransitionTo(TEST_NWEB, AsrState::LISTENING);
  ASSERT_TRUE(adapter.StartListening(TEST_ENV, TEST_ENGINE, TEST_NWEB, "sid4",
                                     AsrAudioInfo{}));

  adapter.InvokeOnComplete("sid4");
  EXPECT_EQ(listener->complete_count, 1);
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::LISTENING);
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       UnregisterListener_001_CallbacksDropped) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  AllowNapiObjectOps();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  ASSERT_TRUE(adapter.StartListening(TEST_ENV, TEST_ENGINE, TEST_NWEB, "sid6",
                                     AsrAudioInfo{}));

  // Engine teardown: the listener goes away but the session routing stays, so
  // late kit callbacks simply resolve to nothing instead of a freed object.
  adapter.UnregisterListener(TEST_NWEB);

  AsrRecognitionResult result{"x", true, false};
  adapter.InvokeOnResult("sid6", result);
  adapter.InvokeOnComplete("sid6");
  adapter.InvokeOnError("sid6", 1002200012);
  EXPECT_EQ(listener->result_count, 0);
  EXPECT_EQ(listener->complete_count, 0);
  EXPECT_EQ(listener->error_count, 0);
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       UnregisterListener_002_KeepsSessionStateAndReleasesListener) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  AllowNapiObjectOps();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  ASSERT_TRUE(adapter.StartListening(TEST_ENV, TEST_ENGINE, TEST_NWEB, "sid7",
                                     AsrAudioInfo{}));
  adapter.TransitionTo(TEST_NWEB, AsrState::CANCELLING);

  std::weak_ptr<AsrListener> weak = listener;
  adapter.UnregisterListener(TEST_NWEB);
  listener.reset();

  // The listener is no longer referenced by the adapter (no leak), while the
  // session state the Process loop still needs is untouched: state_/routing
  // must survive so the CANCELLING branch runs kit cancel() (EraseNweb would
  // report NONE / an empty sessionId instead).
  EXPECT_TRUE(weak.expired());
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::CANCELLING);
  EXPECT_EQ(adapter.GetSessionId(TEST_NWEB), "sid7");
}

TEST_F(ArktsSpeechRecognizerAdapterTest, Invoke_001_UnknownSessionDropped) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  // No StartListening -> "unknown-sid" has no routing; callback must be
  // dropped.
  AsrRecognitionResult result{"x", true, false};
  adapter.InvokeOnResult("unknown-sid", result);
  adapter.InvokeOnError("unknown-sid", 1002200012);
  EXPECT_EQ(listener->result_count, 0);
  EXPECT_EQ(listener->error_count, 0);
}

// --- DefineProperties (JS listener wiring) ---

TEST_F(ArktsSpeechRecognizerAdapterTest, DefineProperties_001_Success) {
  napi_value object = reinterpret_cast<napi_value>(0x30);
  EXPECT_CALL(*g_MockNapiFunctions, napi_define_properties(_, object, 5, _))
      .WillOnce(Return(napi_ok));
  EXPECT_EQ(NapiRecognitionListener::DefineProperties(TEST_ENV, &object),
            napi_ok);
}

// --- Process: ark-runtime creation failure is handled (no crash) ---

TEST_F(ArktsSpeechRecognizerAdapterTest, Process_001_CreateArkRuntimeFails) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
      .WillOnce(Return(napi_invalid_arg));
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  adapter.Process(TEST_NWEB, "zh-CN");
  // Runtime never created -> a service error is surfaced to the listener.
  EXPECT_EQ(listener->error_count, 1);
  EXPECT_EQ(listener->last_error, AsrWebError::kServiceNotAllowed);
}

// --- Process-wide env/engine: created once, reused by later sessions ---

TEST_F(ArktsSpeechRecognizerAdapterTest,
       PersistentEnv_001_EngineRefSurvivesErase) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  // Simulate a cached engine ref set by CreateEngineCallback.
  napi_ref fake_ref = reinterpret_cast<napi_ref>(0x42);
  adapter.SetPersistentEngineRef(fake_ref);
  // EraseNweb (per-session cleanup) must NOT clear the cached engine ref.
  adapter.EraseNweb(TEST_NWEB);
  EXPECT_EQ(adapter.GetPersistentEngineRef(), fake_ref);
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       EnsureEngineForSession_001_ReuseCached) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  AllowNapiObjectOps();
  // Pre-cache an engine ref; EnsureEngineForSession should detect it and
  // transition directly to ENGINE_OK without calling CreateEngine.
  napi_ref fake_ref = reinterpret_cast<napi_ref>(0x99);
  adapter.SetPersistentEngineRef(fake_ref);
  adapter.TransitionTo(TEST_NWEB, AsrState::START);
  EXPECT_TRUE(adapter.EnsureEngineForSession(TEST_NWEB, "zh-CN"));
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::ENGINE_OK);
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       EnsureEngineForSession_002_SyncFailureTerminates) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  ASSERT_TRUE(adapter.EnsurePersistentEnv());
  EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(_, _, _, _))
      .WillOnce(Return(napi_invalid_arg));
  adapter.TransitionTo(TEST_NWEB, AsrState::START);
  EXPECT_FALSE(adapter.EnsureEngineForSession(TEST_NWEB, "zh-CN"));
  // A synchronous createEngine failure must terminate the session instead of
  // leaving the Process loop spinning in WAIT_ENGINE_CALLBACK (P0-1).
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::ERROR);
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       EnsureEngineForSession_003_SyncFailureClearsGuard) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  ASSERT_TRUE(adapter.EnsurePersistentEnv());
  int create_attempts = 0;
  EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(_, _, _, _))
      .WillRepeatedly(Invoke(
          [&create_attempts](napi_env, const char*, const char*, napi_value*) {
            ++create_attempts;
            return napi_invalid_arg;
          }));
  adapter.TransitionTo(TEST_NWEB, AsrState::START);
  EXPECT_FALSE(adapter.EnsureEngineForSession(TEST_NWEB, "zh-CN"));
  // The creation guard must be cleared on failure: a later session has to
  // reach createEngine again instead of returning early forever (P0-1).
  adapter.TransitionTo(TEST_NWEB, AsrState::START);
  EXPECT_FALSE(adapter.EnsureEngineForSession(TEST_NWEB, "zh-CN"));
  EXPECT_EQ(create_attempts, 2);
}

// --- P0-1: the asynchronous createEngine failure paths clear the guard ---

TEST_F(ArktsSpeechRecognizerAdapterTest,
       CreateEngineCallback_001_BusinessErrorClearsGuard) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  adapter.SetCurrentId(TEST_NWEB);
  {
    std::lock_guard<std::mutex> lck(adapter.mtx_);
    adapter.engine_creating_ = true;
  }
  adapter.TransitionTo(TEST_NWEB, AsrState::WAIT_ENGINE_CALLBACK);

  napi_value argv0 = reinterpret_cast<napi_value>(0x51);
  napi_value argv1 = reinterpret_cast<napi_value>(0x52);
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_cb_info(_, _, _, _, _, _))
      .WillOnce(
          Invoke([argv0, argv1](napi_env, napi_callback_info, size_t* argc,
                                napi_value* argv, napi_value*, void** data) {
            *argc = 2;
            argv[0] = argv0;
            argv[1] = argv1;
            *data = nullptr;
            return napi_ok;
          }));
  EXPECT_CALL(*g_MockNapiFunctions, napi_typeof(_, argv0, _))
      .WillOnce(DoAll(SetArgPointee<2>(napi_string), Return(napi_ok)));

  ArktsSpeechRecognizerAdapter::CreateEngineCallback(
      TEST_ENV, reinterpret_cast<napi_callback_info>(0x40));

  // A business error must clear the guard, otherwise every later session spins
  // in START and never reaches createEngine again (P0-1).
  EXPECT_FALSE(adapter.engine_creating_);
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::ERROR);
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       CreateEngineCallback_002_AttributedByCallbackData) {
  const int kOtherNweb = 2002;
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  // current_id_ points at another session; the callback data must win.
  // kOtherNweb is the session that actually issued createEngine and is still
  // waiting (r14: the success path is a CAS from WAIT_ENGINE_CALLBACK, so a
  // session without that state entry is left untouched).
  adapter.SetCurrentId(TEST_NWEB);
  {
    std::lock_guard<std::mutex> lck(adapter.mtx_);
    adapter.engine_creating_ = true;
  }
  adapter.TransitionTo(TEST_NWEB, AsrState::WAIT_ENGINE_CALLBACK);
  adapter.TransitionTo(kOtherNweb, AsrState::WAIT_ENGINE_CALLBACK);

  napi_value argv0 = reinterpret_cast<napi_value>(0x53);
  napi_value argv1 = reinterpret_cast<napi_value>(0x54);
  napi_ref ref = reinterpret_cast<napi_ref>(0x60);
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_cb_info(_, _, _, _, _, _))
      .WillOnce(
          Invoke([argv0, argv1](napi_env, napi_callback_info, size_t* argc,
                                napi_value* argv, napi_value*, void** data) {
            *argc = 2;
            argv[0] = argv0;
            argv[1] = argv1;
            *data = reinterpret_cast<void*>(static_cast<intptr_t>(kOtherNweb));
            return napi_ok;
          }));
  EXPECT_CALL(*g_MockNapiFunctions, napi_typeof(_, argv0, _))
      .WillOnce(DoAll(SetArgPointee<2>(napi_undefined), Return(napi_ok)));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_reference(_, argv1, 1, _))
      .WillOnce(DoAll(SetArgPointee<3>(ref), Return(napi_ok)));

  ArktsSpeechRecognizerAdapter::CreateEngineCallback(
      TEST_ENV, reinterpret_cast<napi_callback_info>(0x41));

  EXPECT_EQ(adapter.GetState(kOtherNweb), AsrState::ENGINE_OK);
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::WAIT_ENGINE_CALLBACK);
  EXPECT_EQ(adapter.GetPersistentEngineRef(), ref);
  EXPECT_FALSE(adapter.engine_creating_);
  adapter.EraseNweb(kOtherNweb);
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       CreateEngineCallback_003_SuccessOverwritesFinishState) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  {
    std::lock_guard<std::mutex> lck(adapter.mtx_);
    adapter.engine_creating_ = true;
  }
  // stop() landed while createEngine was in flight.
  adapter.TransitionTo(TEST_NWEB, AsrState::FINISHING);

  napi_value argv0 = reinterpret_cast<napi_value>(0x55);
  napi_value argv1 = reinterpret_cast<napi_value>(0x56);
  napi_ref ref = reinterpret_cast<napi_ref>(0x61);
  const int nweb = TEST_NWEB;
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_cb_info(_, _, _, _, _, _))
      .WillOnce(Invoke([argv0, argv1, nweb](napi_env, napi_callback_info,
                                            size_t* argc, napi_value* argv,
                                            napi_value*, void** data) {
        *argc = 2;
        argv[0] = argv0;
        argv[1] = argv1;
        *data = reinterpret_cast<void*>(static_cast<intptr_t>(nweb));
        return napi_ok;
      }));
  EXPECT_CALL(*g_MockNapiFunctions, napi_typeof(_, argv0, _))
      .WillOnce(DoAll(SetArgPointee<2>(napi_undefined), Return(napi_ok)));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_reference(_, argv1, 1, _))
      .WillOnce(DoAll(SetArgPointee<3>(ref), Return(napi_ok)));

  ArktsSpeechRecognizerAdapter::CreateEngineCallback(
      TEST_ENV, reinterpret_cast<napi_callback_info>(0x42));

  // Current implementation: the success path unconditionally moves the state
  // to ENGINE_OK, so a stop() that landed during createEngine is overwritten
  // (the loop then proceeds to setListener/startListening). The engine ref is
  // cached and the creation guard is cleared regardless.
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::ENGINE_OK);
  EXPECT_EQ(adapter.GetPersistentEngineRef(), ref);
  EXPECT_FALSE(adapter.engine_creating_);
}

// --- P0-6: abort/stop before the worker dequeues Process ---

TEST_F(ArktsSpeechRecognizerAdapterTest,
       Process_002_AbortedBeforeStartDropped) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  // Engine teardown order: EndRecognition() -> CANCELLING, destructor -> Exit.
  adapter.TransitionTo(TEST_NWEB, AsrState::CANCELLING);
  adapter.Exit(TEST_NWEB);
  // The queued Process task then runs. It must not resurrect the session: no
  // kit session exists yet, so there is nothing to cancel, and resetting
  // exit_/state_ would run a zombie loop forever.
  EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(_, _, _, _))
      .Times(0);

  adapter.Process(TEST_NWEB, "zh-CN");

  EXPECT_TRUE(adapter.GetSessionId(TEST_NWEB).empty());
  EXPECT_TRUE(adapter.IsExit(TEST_NWEB));
  EXPECT_EQ(listener->error_count, 0);
}

// --- r12: every dead end in the Process loop terminates the session ---

TEST_F(ArktsSpeechRecognizerAdapterTest, Process_003_OpenScopeFailsTerminates) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  EXPECT_CALL(*g_MockNapiFunctions, napi_open_handle_scope(_, _))
      .WillRepeatedly(Return(napi_generic_failure));

  adapter.Process(TEST_NWEB, "zh-CN");

  // A tick without a handle scope cannot be trusted: surface the error and
  // leave instead of pinning handles to the runtime root scope forever.
  EXPECT_EQ(listener->error_count, 1);
  EXPECT_EQ(listener->last_error, AsrWebError::kServiceNotAllowed);
  EXPECT_TRUE(adapter.IsExit(TEST_NWEB));
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       Process_004_ListeningEngineUnavailableTerminates) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  adapter.SetPersistentEngineRef(reinterpret_cast<napi_ref>(0x99));
  AllowEngineFlow();
  AllowProcessLoop();
  // ENGINE_OK and LISTENER ticks resolve the engine; the LISTENING tick does
  // not, which must end the session instead of spinning.
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_reference_value(_, _, _))
      .WillOnce(DoAll(SetArgPointee<2>(TEST_ENGINE), Return(napi_ok)))
      .WillOnce(DoAll(SetArgPointee<2>(TEST_ENGINE), Return(napi_ok)))
      .WillOnce(Return(napi_generic_failure));

  adapter.Process(TEST_NWEB, "zh-CN");

  EXPECT_EQ(listener->error_count, 1);
  EXPECT_TRUE(adapter.IsExit(TEST_NWEB));
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       Process_005_WriteAudioFailureTerminates) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  adapter.SetPersistentEngineRef(reinterpret_cast<napi_ref>(0x99));
  AllowEngineFlow();
  AllowProcessLoop();
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_reference_value(_, _, _))
      .WillRepeatedly(DoAll(SetArgPointee<2>(TEST_ENGINE), Return(napi_ok)));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_arraybuffer(_, _, _, _))
      .WillRepeatedly(Invoke([](napi_env, size_t, void** dst, napi_value* out) {
        static uint8_t buffer[4096] = {0};
        *dst = buffer;
        *out = reinterpret_cast<napi_value>(0x70);
        return napi_ok;
      }));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_typedarray(_, _, _, _, _, _))
      .WillRepeatedly(Return(napi_ok));
  // writeAudio is the only two-argument function call: make it fail.
  EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(_, _, _, _, _, _))
      .WillRepeatedly(Invoke([](napi_env, napi_value, napi_value, size_t argc,
                                const napi_value*, napi_value*) {
        return argc == 2 ? napi_generic_failure : napi_ok;
      }));

  uint8_t pcm[640] = {0};
  adapter.EnqueueAudio(TEST_NWEB, pcm, sizeof(pcm));
  adapter.Process(TEST_NWEB, "zh-CN");

  EXPECT_EQ(listener->error_count, 1);
  EXPECT_TRUE(adapter.IsExit(TEST_NWEB));
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       Process_006_StopBeforeStartIsOverwrittenByStart) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  // stop() lands after Process was posted but before the worker ran it: the
  // Web FSM is already in WAITING_FINAL_RESULT.
  adapter.TransitionTo(TEST_NWEB, AsrState::FINISHING);
  AllowProcessLoop();
  // Current implementation: the pre-terminated check only covers CANCELLING
  // and Exit, and Process() then unconditionally moves the state to START.
  // A stop() in this window is therefore lost and a kit session is created.
  EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(_, _, _, _))
      .Times(1);

  adapter.Process(TEST_NWEB, "zh-CN");

  // The freshly created session never receives an engine callback in this
  // mock, so it ends through the error path; the local completion never fires.
  EXPECT_EQ(listener->complete_count, 0);
  EXPECT_EQ(listener->error_count, 1);
  EXPECT_TRUE(adapter.IsExit(TEST_NWEB));
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::NONE);
}

TEST_F(ArktsSpeechRecognizerAdapterTest, Process_007_WritesOneChunkPerTick) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  adapter.SetPersistentEngineRef(reinterpret_cast<napi_ref>(0x99));
  AllowEngineFlow();
  // Count writeAudio calls per tick; the pump runs once at the end of a tick.
  int writes = 0;
  int max_writes_per_tick = 0;
  EXPECT_CALL(*g_MockNapiFunctions, napi_open_handle_scope(_, _))
      .WillRepeatedly(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_close_handle_scope(_, _))
      .WillRepeatedly(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_run_event_loop(_, _))
      .WillRepeatedly(Invoke([&](napi_env, napi_event_mode) {
        if (writes > max_writes_per_tick) {
          max_writes_per_tick = writes;
        }
        writes = 0;
        return napi_ok;
      }));
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_reference_value(_, _, _))
      .WillRepeatedly(DoAll(SetArgPointee<2>(TEST_ENGINE), Return(napi_ok)));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_arraybuffer(_, _, _, _))
      .WillRepeatedly(Invoke([](napi_env, size_t, void** dst, napi_value* out) {
        static uint8_t buffer[4096] = {0};
        *dst = buffer;
        *out = reinterpret_cast<napi_value>(0x70);
        return napi_ok;
      }));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_typedarray(_, _, _, _, _, _))
      .WillRepeatedly(Return(napi_ok));
  // writeAudio is the only two-argument call. Fail the 5th one so the loop
  // ends after every queued chunk has been fed to the kit.
  int write_calls = 0;
  EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(_, _, _, _, _, _))
      .WillRepeatedly(Invoke(
          [&writes, &write_calls](napi_env, napi_value, napi_value, size_t argc,
                                  const napi_value*, napi_value*) {
            if (argc != 2) {
              return napi_ok;
            }
            ++writes;
            ++write_calls;
            return write_calls >= 5 ? napi_generic_failure : napi_ok;
          }));

  uint8_t pcm[640] = {0};
  for (int i = 0; i < 5; ++i) {
    adapter.EnqueueAudio(TEST_NWEB, pcm, sizeof(pcm));
  }
  adapter.Process(TEST_NWEB, "zh-CN");

  // Current implementation feeds exactly one chunk per 20ms tick, so the five
  // queued chunks take five ticks and each tick writes at most one chunk.
  EXPECT_EQ(max_writes_per_tick, 1);
  EXPECT_EQ(write_calls, 5);
  EXPECT_EQ(listener->error_count, 1);
  EXPECT_TRUE(adapter.IsExit(TEST_NWEB));
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       Process_008_StopDuringStartListeningIsOverwritten) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  adapter.SetPersistentEngineRef(reinterpret_cast<napi_ref>(0x99));
  AllowEngineFlow();
  EXPECT_CALL(*g_MockNapiFunctions, napi_open_handle_scope(_, _))
      .WillRepeatedly(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_close_handle_scope(_, _))
      .WillRepeatedly(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_reference_value(_, _, _))
      .WillRepeatedly(DoAll(SetArgPointee<2>(TEST_ENGINE), Return(napi_ok)));

  // Track which engine method the loop is about to call via the property
  // fetch that precedes every napi_call_function.
  std::string last_method;
  int finish_calls = 0;
  int cancel_calls = 0;
  bool stop_flipped = false;
  bool cancel_flipped = false;
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_named_property(_, _, _, _))
      .WillRepeatedly(Invoke(
          [&last_method](napi_env, napi_value, const char* name, napi_value*) {
            last_method = name;
            return napi_ok;
          }));
  // stop() racing startListening: the Web FSM moved to WAITING_FINAL_RESULT
  // while the kit call is in flight.
  bool listening_overwrote_stop = false;
  EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(_, _, _, _, _, _))
      .WillRepeatedly(Invoke([&](napi_env, napi_value, napi_value, size_t argc,
                                 const napi_value*, napi_value*) {
        if (argc == 1 && last_method == "startListening" && !stop_flipped) {
          adapter.TransitionTo(TEST_NWEB, AsrState::FINISHING);
          stop_flipped = true;
        }
        if (last_method == "finish") {
          ++finish_calls;
        }
        if (last_method == "cancel") {
          ++cancel_calls;
        }
        return napi_ok;
      }));
  EXPECT_CALL(*g_MockNapiFunctions, napi_run_event_loop(_, _))
      .WillRepeatedly(Invoke([&](napi_env, napi_event_mode) {
        if (stop_flipped && !cancel_flipped) {
          // Current implementation: StartListening success unconditionally
          // transitions to LISTENING, discarding the FINISHING set by stop().
          listening_overwrote_stop =
              adapter.GetState(TEST_NWEB) == AsrState::LISTENING;
          // End the loop deterministically through the abort path.
          adapter.TransitionTo(TEST_NWEB, AsrState::CANCELLING);
          adapter.Exit(TEST_NWEB);
          cancel_flipped = true;
        }
        return napi_ok;
      }));

  adapter.Process(TEST_NWEB, "zh-CN");

  // The stop() request is lost: the session keeps listening instead of going
  // through finish(), and only the later abort cleans it up via cancel().
  EXPECT_TRUE(stop_flipped);
  EXPECT_TRUE(listening_overwrote_stop);
  EXPECT_EQ(finish_calls, 0);
  EXPECT_EQ(cancel_calls, 1);
  EXPECT_EQ(listener->complete_count, 0);  // finish()/onComplete never ran
  EXPECT_EQ(listener->error_count, 0);
  EXPECT_TRUE(adapter.IsExit(TEST_NWEB));
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::NONE);
}

// --- createEngine terminal paths: the guard must never stay set (P0-1) ---

TEST_F(ArktsSpeechRecognizerAdapterTest,
       CreateEngineCallback_004_ReferenceFailureClearsGuard) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  const int nweb = TEST_NWEB;
  {
    std::lock_guard<std::mutex> lck(adapter.mtx_);
    adapter.engine_creating_ = true;
  }
  adapter.TransitionTo(nweb, AsrState::WAIT_ENGINE_CALLBACK);

  napi_value argv0 = reinterpret_cast<napi_value>(0x61);
  napi_value argv1 = reinterpret_cast<napi_value>(0x62);
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_cb_info(_, _, _, _, _, _))
      .WillOnce(Invoke([argv0, argv1, nweb](napi_env, napi_callback_info,
                                            size_t* argc, napi_value* argv,
                                            napi_value*, void** data) {
        *argc = 2;
        argv[0] = argv0;
        argv[1] = argv1;
        *data = reinterpret_cast<void*>(static_cast<intptr_t>(nweb));
        return napi_ok;
      }));
  EXPECT_CALL(*g_MockNapiFunctions, napi_typeof(_, argv0, _))
      .WillOnce(DoAll(SetArgPointee<2>(napi_undefined), Return(napi_ok)));
  // Success path, but the engine cannot be pinned into the runtime.
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_reference(_, argv1, 1, _))
      .WillOnce(Return(napi_generic_failure));

  ArktsSpeechRecognizerAdapter::CreateEngineCallback(
      TEST_ENV, reinterpret_cast<napi_callback_info>(0x41));

  EXPECT_FALSE(adapter.engine_creating_);
  EXPECT_EQ(adapter.GetState(nweb), AsrState::ERROR);
  EXPECT_EQ(adapter.GetPersistentEngineRef(), nullptr);
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       CreateEngineCallback_005_FallsBackToCurrentId) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  adapter.SetCurrentId(TEST_NWEB);
  {
    std::lock_guard<std::mutex> lck(adapter.mtx_);
    adapter.engine_creating_ = true;
  }
  adapter.TransitionTo(TEST_NWEB, AsrState::WAIT_ENGINE_CALLBACK);

  napi_value argv0 = reinterpret_cast<napi_value>(0x63);
  napi_value argv1 = reinterpret_cast<napi_value>(0x64);
  napi_ref ref = reinterpret_cast<napi_ref>(0x65);
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_cb_info(_, _, _, _, _, _))
      .WillOnce(
          Invoke([argv0, argv1](napi_env, napi_callback_info, size_t* argc,
                                napi_value* argv, napi_value*, void** data) {
            *argc = 2;
            argv[0] = argv0;
            argv[1] = argv1;
            *data = nullptr;  // callback created without session data
            return napi_ok;
          }));
  EXPECT_CALL(*g_MockNapiFunctions, napi_typeof(_, argv0, _))
      .WillOnce(DoAll(SetArgPointee<2>(napi_undefined), Return(napi_ok)));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_reference(_, argv1, 1, _))
      .WillOnce(DoAll(SetArgPointee<3>(ref), Return(napi_ok)));

  ArktsSpeechRecognizerAdapter::CreateEngineCallback(
      TEST_ENV, reinterpret_cast<napi_callback_info>(0x42));

  // Without callback data the session is attributed to current_id_.
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::ENGINE_OK);
  EXPECT_EQ(adapter.GetPersistentEngineRef(), ref);
  EXPECT_FALSE(adapter.engine_creating_);
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       CreateEngineCallback_006_BadArgsLeavesSessionUntouched) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  const int nweb = TEST_NWEB;
  {
    std::lock_guard<std::mutex> lck(adapter.mtx_);
    adapter.engine_creating_ = true;
  }
  adapter.TransitionTo(nweb, AsrState::WAIT_ENGINE_CALLBACK);

  EXPECT_CALL(*g_MockNapiFunctions, napi_get_cb_info(_, _, _, _, _, _))
      .WillOnce(Return(napi_invalid_arg));
  // A malformed callback must not be attributed to any session.
  EXPECT_CALL(*g_MockNapiFunctions, napi_typeof(_, _, _)).Times(0);
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_reference(_, _, _, _)).Times(0);

  ArktsSpeechRecognizerAdapter::CreateEngineCallback(
      TEST_ENV, reinterpret_cast<napi_callback_info>(0x43));

  // Nothing is decided here; the session keeps waiting (H1: only a timeout
  // can end it, which is why this path must stay observable in logs).
  EXPECT_TRUE(adapter.engine_creating_);
  EXPECT_EQ(adapter.GetState(nweb), AsrState::WAIT_ENGINE_CALLBACK);
  EXPECT_EQ(adapter.GetPersistentEngineRef(), nullptr);
}

TEST_F(ArktsSpeechRecognizerAdapterTest,
       EnsureEngineForSession_004_CreationInFlightRejected) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  adapter.TransitionTo(TEST_NWEB, AsrState::START);
  {
    std::lock_guard<std::mutex> lck(adapter.mtx_);
    adapter.engine_creating_ = true;  // another session already issued it
  }
  // The guard rejects the request before any NAPI call is made.
  EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(_, _, _, _))
      .Times(0);

  EXPECT_FALSE(adapter.EnsureEngineForSession(TEST_NWEB, "zh-CN"));
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::START);
  EXPECT_TRUE(adapter.engine_creating_);
}

// --- kit wrapper success paths ---

TEST_F(ArktsSpeechRecognizerAdapterTest, WriteAudio_003_Success) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_named_property(_, _, _, _))
      .WillRepeatedly(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_string_utf8(_, _, _, _))
      .WillRepeatedly(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_arraybuffer(_, _, _, _))
      .WillRepeatedly(Invoke([](napi_env, size_t, void** dst, napi_value* out) {
        static uint8_t buffer[4096] = {0};
        *dst = buffer;
        *out = reinterpret_cast<napi_value>(0x71);
        return napi_ok;
      }));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_typedarray(_, _, _, _, _, _))
      .WillRepeatedly(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(_, _, _, 2, _, _))
      .WillOnce(Return(napi_ok));

  std::vector<uint8_t> chunk(640, 0x5A);
  EXPECT_TRUE(adapter.WriteAudio(TEST_ENV, TEST_ENGINE, "sid-write",
                                 chunk.data(), chunk.size()));
}

TEST_F(ArktsSpeechRecognizerAdapterTest, Finish_002_Success) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_named_property(_, _, _, _))
      .WillRepeatedly(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_string_utf8(_, _, _, _))
      .WillRepeatedly(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(_, _, _, 1, _, _))
      .WillOnce(Return(napi_ok));

  EXPECT_TRUE(adapter.Finish(TEST_ENV, TEST_ENGINE, "sid-finish"));
}

TEST_F(ArktsSpeechRecognizerAdapterTest, Cancel_002_Success) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  EXPECT_CALL(*g_MockNapiFunctions, napi_get_named_property(_, _, _, _))
      .WillRepeatedly(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_create_string_utf8(_, _, _, _))
      .WillRepeatedly(Return(napi_ok));
  EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(_, _, _, 1, _, _))
      .WillOnce(Return(napi_ok));

  EXPECT_TRUE(adapter.Cancel(TEST_ENV, TEST_ENGINE, "sid-cancel"));
}

// --- session teardown ---

TEST_F(ArktsSpeechRecognizerAdapterTest, EraseNweb_001_ClearsAllSessionState) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  AllowNapiObjectOps();
  ASSERT_TRUE(adapter.StartListening(TEST_ENV, TEST_ENGINE, TEST_NWEB, "sid-e",
                                     AsrAudioInfo{}));
  std::vector<uint8_t> pcm(700, 1);
  adapter.EnqueueAudio(TEST_NWEB, pcm.data(), pcm.size());
  adapter.TransitionTo(TEST_NWEB, AsrState::LISTENING);

  adapter.EraseNweb(TEST_NWEB);

  // Everything per-session is dropped: routing, PCM backlog, listener and
  // state/exit entries (the Process loop would never run again for this id).
  EXPECT_EQ(adapter.GetSessionId(TEST_NWEB), "");
  std::vector<uint8_t> drained;
  EXPECT_FALSE(adapter.TakeAudioChunk(TEST_NWEB, &drained));
  EXPECT_TRUE(drained.empty());
  EXPECT_EQ(adapter.GetListener(TEST_NWEB), nullptr);
  EXPECT_EQ(adapter.GetState(TEST_NWEB), AsrState::NONE);
  EXPECT_TRUE(adapter.IsExit(TEST_NWEB));
}

TEST_F(ArktsSpeechRecognizerAdapterTest, InvokeOnError_002_MapsEveryKitCode) {
  auto& adapter = ArktsSpeechRecognizerAdapter::GetInstance();
  auto listener = std::make_shared<RecordingListener>();
  adapter.RegisterListener(TEST_NWEB, listener);
  AllowNapiObjectOps();
  ASSERT_TRUE(adapter.StartListening(TEST_ENV, TEST_ENGINE, TEST_NWEB,
                                     "sid-map", AsrAudioInfo{}));

  struct ErrorCase {
    int32_t code;
    AsrWebError expected;
  };
  const ErrorCase kCases[] = {
      {1002200012, AsrWebError::kNotAllowed},
      {1002200001, AsrWebError::kServiceNotAllowed},
      {1002200006, AsrWebError::kServiceNotAllowed},
      {1002200007, AsrWebError::kServiceNotAllowed},
      {1002200008, AsrWebError::kServiceNotAllowed},
      {1002200002, AsrWebError::kNetwork},
      {1002200003, AsrWebError::kNetwork},
      {1002200004, AsrWebError::kNetwork},
      {1002200005, AsrWebError::kNetwork},
      {1002200009, AsrWebError::kNetwork},
      {1002200010, AsrWebError::kNetwork},
      {1002200011, AsrWebError::kNetwork},
      {401, AsrWebError::kNetwork},
  };
  for (const ErrorCase& error_case : kCases) {
    adapter.InvokeOnError("sid-map", error_case.code);
    EXPECT_EQ(listener->last_error, error_case.expected) << error_case.code;
  }
  EXPECT_EQ(listener->error_count,
            static_cast<int>(sizeof(kCases) / sizeof(kCases[0])));
}

}  // namespace NWeb
}  // namespace OHOS
#endif  // BUILDFLAG(ARKWEB_TEST)
