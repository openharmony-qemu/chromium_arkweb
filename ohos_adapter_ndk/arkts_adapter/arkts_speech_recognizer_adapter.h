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

#ifndef ARKTS_SPEECH_RECOGNIZER_ADAPTER_H
#define ARKTS_SPEECH_RECOGNIZER_ADAPTER_H

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "js_native_api.h"
#include "napi/native_api.h"

// Adapter session state, driven by the Process loop.
enum class AsrState {
  START,                 // Process begin.
  WAIT_ENGINE_CALLBACK,  // createEngine issued, awaiting kit callback.
  ENGINE_OK,             // engine ready.
  LISTENER,              // setListener issued.
  LISTENING,             // startListening done, draining audio -> writeAudio.
  FINISHING,   // Web stop() -> finish() issued, awaiting final result.
  CANCELLING,  // Web abort()/cleanup -> cancel() issued.
  ERROR,
  NONE,
};

// PCM format required by the kit. Matches Chromium Web Speech's fixed
// 16kHz/16-bit/mono, so no resampling is needed upstream.
struct AsrAudioInfo {
  std::string audioType = "pcm";
  int32_t sampleRate = 16000;
  int32_t sampleBit = 16;
  int32_t soundChannel = 1;
};

struct AsrRecognitionResult {
  std::string text;
  bool isFinal = false;
  bool isLast = false;
};

enum class AsrWebError {
  kNone,
  kNoSpeech,
  kAborted,
  kAudioCapture,
  kNetwork,
  kNotAllowed,
  kServiceNotAllowed,
  kLanguageNotSupported,
  kNoMatch,
};

// Engine-side listener. Invoked on the Ark-runtime thread; the engine hops to
// the Chromium expected runner before calling its delegate.
// Instances are owned by std::shared_ptr: the adapter keeps a strong reference
// in its registry and copies it before every invocation, so a listener that is
// unregistered (engine teardown) while a call is in flight stays alive until
// the call returns. The adapter invokes listeners without holding its registry
// mutex, so an implementation may call back into the adapter.
class AsrListener {
 public:
  virtual ~AsrListener() = default;
  virtual void OnStart(const std::string& sessionId) {}
  // eventCode: 1 = audio begin (vadBegin), 3 = audio end (vadEnd).
  virtual void OnEvent(const std::string& sessionId, int eventCode) {}
  virtual void OnResult(const std::string& sessionId,
                        const AsrRecognitionResult& result) {}
  virtual void OnComplete(const std::string& sessionId) {}
  virtual void OnError(const std::string& sessionId, AsrWebError error) {}
};

class NapiRecognitionListener {
 public:
  NapiRecognitionListener() = default;
  ~NapiRecognitionListener() = default;

  static napi_status DefineProperties(napi_env env, napi_value* object);
  static napi_value JS_OnStart(napi_env env, napi_callback_info cbinfo);
  static napi_value JS_OnEvent(napi_env env, napi_callback_info cbinfo);
  static napi_value JS_OnResult(napi_env env, napi_callback_info cbinfo);
  static napi_value JS_OnComplete(napi_env env, napi_callback_info cbinfo);
  static napi_value JS_OnError(napi_env env, napi_callback_info cbinfo);
};

class ArktsSpeechRecognizerAdapter {
 public:
  static ArktsSpeechRecognizerAdapter& GetInstance();

  std::string GetBundleName();

  napi_value CreateEngine(napi_env env, int nweb, const std::string& lang);
  napi_value SetListener(napi_env env, napi_value engine, int nweb);
  napi_value GetEngine(napi_env env, napi_ref ref);
  bool StartListening(napi_env env,
                      napi_value engine,
                      int nweb,
                      const std::string& session_id,
                      const AsrAudioInfo& info);
  // Sends one PCM chunk to the kit. 640B(20ms) or 1280B(40ms).
  bool WriteAudio(napi_env env,
                  napi_value engine,
                  const std::string& session_id,
                  const uint8_t* data,
                  size_t size);
  bool Finish(napi_env env, napi_value engine, const std::string& session_id);
  bool Cancel(napi_env env, napi_value engine, const std::string& session_id);
  void Shutdown(napi_env env, napi_value engine);
  bool ListLanguages(napi_env env,
                     napi_value engine,
                     std::vector<std::string>* out);

  // Engine entry points (called from the content engine, IO thread)
  // Spawns the Ark runtime worker: createEngine(lang) -> setListener ->
  // startListening, then drains the audio buffer calling WriteAudio on the
  // 20ms/640B cadence until TransitionTo(FINISHING/CANCELLING) or Exit.
  void Process(int nweb, const std::string& lang);
  // Thread-safe PCM enqueue. The engine calls this from TakeAudioChunk; the
  // Process loop re-chunks to 640B before WriteAudio.
  void EnqueueAudio(int nweb, const uint8_t* data, size_t size);
  // Drain up to one 640B chunk from the per-nweb buffer; returns false if the
  // buffer has fewer than kWriteAudioChunkBytes bytes pending.
  bool TakeAudioChunk(int nweb, std::vector<uint8_t>* out);
  // Bytes currently queued for |nweb| (diagnostics / backlog warning).
  size_t GetPendingAudioBytes(int nweb);

  void TransitionTo(int nweb, AsrState state);
  // Compare-and-set: moves |nweb| to |next| only if it is still |expected|.
  // The worker uses this so that a stop()/abort() which landed while a kit
  // call was in flight gets followed instead of overwritten. Returns false
  // when the session is gone or has already moved on.
  bool TransitionFrom(int nweb, AsrState expected, AsrState next);
  AsrState GetState(int nweb);
  void Exit(int nweb);
  bool IsExit(int nweb);
  void EraseNweb(int nweb);
  // The adapter holds a strong reference to |listener|; concurrent InvokeOnXxx
  // calls keep their own copy, so unregistering (or EraseNweb) never frees a
  // listener that is still executing.
  void RegisterListener(int nweb, std::shared_ptr<AsrListener> listener);
  void UnregisterListener(int nweb);
  std::shared_ptr<AsrListener> GetListener(int nweb);
  void InvokeOnStart(const std::string& session_id);
  void InvokeOnEvent(const std::string& session_id, int event_code);
  void InvokeOnResult(const std::string& session_id,
                      const AsrRecognitionResult& result);
  void InvokeOnComplete(const std::string& session_id);
  void InvokeOnError(const std::string& session_id, int32_t error_code);
  std::string GetSessionId(int nweb);
  void SetCurrentId(int nweb);
  int GetCurrentId();

  static napi_value CreateEngineCallback(napi_env env, napi_callback_info info);
  static napi_value ListLanguagesCallback(napi_env env,
                                          napi_callback_info info);

  // --- Process-wide Ark runtime + cached engine ---
  // The Core Speech Kit binds the engine object to the Ark runtime (env) that
  // created it: if the runtime is destroyed after a session, the next
  // createEngine hands back an object that the new env cannot touch
  // (napi_get_named_property fails -> setListener fails). The runtime and the
  // engine therefore live for the whole process; only per-session state
  // (sessionId / audio routing) is cleaned up when Process exits.
  bool EnsurePersistentEnv();
  napi_env GetPersistentEnv();
  bool EnsureEngineForSession(int nweb, const std::string& lang);
  napi_ref GetPersistentEngineRef();
  void SetPersistentEngineRef(napi_ref ref);

 private:
  ArktsSpeechRecognizerAdapter() = default;
  ~ArktsSpeechRecognizerAdapter() = default;

  static AsrWebError MapErrorCode(int32_t code);
  // Route a kit callback sessionId back to its nweb (-1 if unknown/closed).
  int NwebForSession(const std::string& session_id);
  // Resolve the listener for a sessionId; caller must hold mtx_.
  std::shared_ptr<AsrListener> ListenerForSessionLocked(
      const std::string& session_id);

  std::mutex mtx_;
  std::map<int, napi_ref> engineRef_;
  std::map<int, AsrState> state_;
  std::map<int, bool> exit_;
  std::map<int, std::shared_ptr<AsrListener>> listeners_;
  std::map<int, std::string> sessions_;
  std::map<std::string, int> sessionNweb_;
  std::map<int, std::vector<uint8_t>> audioBuffer_;
  int current_id_ = -1;
  static uint32_t count_;

  // Process-wide Ark runtime + cached engine (intentionally never destroyed
  // per session; see EnsurePersistentEnv above).
  napi_env persistent_env_ = nullptr;
  napi_ref persistent_engine_ref_ = nullptr;
  // true while createEngine callback is pending
  bool engine_creating_ = false;
};

#endif  // ARKTS_SPEECH_RECOGNIZER_ADAPTER_H
