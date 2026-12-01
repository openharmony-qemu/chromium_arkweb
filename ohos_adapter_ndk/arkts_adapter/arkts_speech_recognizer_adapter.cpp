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

#include "arkts_speech_recognizer_adapter.h"

#include <bundle/native_interface_bundle.h>
#include <sys/types.h>
#include <unistd.h>

#include <chrono>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <utility>

#include "base/logging.h"
#include "third_party/bounds_checking_function/include/securec.h"

#define DECLARE_NAPI_FUNCTION(name, func) \
  { (name), nullptr, (func), nullptr, nullptr, nullptr, napi_default, nullptr }

namespace {
#undef LOG_DOMAIN
#undef LOG_TAG
#define LOG_DOMAIN 0x3200
#define LOG_TAG "NAPI_ASR"
// Kit writeAudio cadence, 640B = 20ms of 16kHz/16-bit/mono PCM.
constexpr uint32_t ASR_INTERVAL_MS = 20;
constexpr size_t kWriteAudioChunkBytes = 640;
// One 640B chunk per 20ms tick matches the 32KB/s producer exactly, but the
// tick's work adds latency, so a single chunk per tick falls behind. Drain up
// to this many chunks per tick to keep up.
constexpr int kMaxChunksPerTick = 4;
// Warn (once per crossing) when a session's PCM backlog exceeds ~32s of audio.
constexpr size_t kMaxPendingAudioBytes = 1024 * 1024;
// recognitionMode: 1 = app feeds audio via writeAudio.
constexpr int32_t kRecognitionModeWriteAudio = 1;
constexpr int32_t kOfflineMode = 1;
// recognizerMode: long mode keeps one kit session across sub-sentences
// (vadEnd=500ms only closes a clause, it does not end recognition).
const char* const kRecognizerModeLong = "long";
// Long mode supports up to 8h. Without this the kit default (20000ms) applies
// and any utterance longer than 20s fails with 1002200003.
constexpr int32_t kLongMaxAudioDurationMs = 8 * 60 * 60 * 1000;
const char* const kAsrModule = "@hms.ai.speechRecognizer";
const char* const kDefaultSupportedLang = "zh-CN";

bool NapiParseString(napi_env env, napi_value argv, std::string& out) {
  napi_valuetype type = napi_undefined;
  napi_typeof(env, argv, &type);
  if (type != napi_string) {
    return false;
  }
  size_t size = 0;
  napi_get_value_string_utf8(env, argv, nullptr, 0, &size);
  std::vector<char> buf(size + 1);
  size_t written = 0;
  napi_get_value_string_utf8(env, argv, buf.data(), buf.size(), &written);
  if (written != size) {
    return false;
  }
  out.assign(buf.data(), size);
  return true;
}

bool NapiParseInt32(napi_env env, napi_value argv, int32_t& out) {
  napi_valuetype type = napi_undefined;
  napi_typeof(env, argv, &type);
  if (type != napi_number) {
    return false;
  }
  int32_t v = 0;
  if (napi_get_value_int32(env, argv, &v) != napi_ok) {
    return false;
  }
  out = v;
  return true;
}

bool NapiParseBool(napi_env env, napi_value argv, bool& out) {
  napi_valuetype type = napi_undefined;
  napi_typeof(env, argv, &type);
  if (type != napi_boolean) {
    return false;
  }
  bool v = false;
  if (napi_get_value_bool(env, argv, &v) != napi_ok) {
    return false;
  }
  out = v;
  return true;
}

void SetStringProp(napi_env env,
                   napi_value obj,
                   const char* key,
                   const std::string& value) {
  napi_value js;
  napi_create_string_utf8(env, value.c_str(), value.size(), &js);
  napi_set_named_property(env, obj, key, js);
}

void SetInt32Prop(napi_env env,
                  napi_value obj,
                  const char* key,
                  int32_t value) {
  napi_value js;
  napi_create_int32(env, value, &js);
  napi_set_named_property(env, obj, key, js);
}
}  // namespace

uint32_t ArktsSpeechRecognizerAdapter::count_ = 0;

ArktsSpeechRecognizerAdapter& ArktsSpeechRecognizerAdapter::GetInstance() {
  static ArktsSpeechRecognizerAdapter instance;
  return instance;
}

std::string ArktsSpeechRecognizerAdapter::GetBundleName() {
  auto module = OH_NativeBundle_GetMainElementName();
  if (module.bundleName == nullptr || module.moduleName == nullptr) {
    LOG(ERROR) << "ASR get bundle name failed";
    return "";
  }
  std::string bundleName = module.bundleName;
  std::string moduleName = module.moduleName;
  return bundleName + "/" + moduleName;
}

napi_value ArktsSpeechRecognizerAdapter::CreateEngine(napi_env env,
                                                      int nweb,
                                                      const std::string& lang) {
  LOG(INFO) << "ASR createEngine nweb:" << nweb << " lang:" << lang;
  napi_value module = nullptr;
  if (napi_load_module_with_info(env, kAsrModule, GetBundleName().c_str(),
                                 &module) != napi_ok) {
    LOG(ERROR) << "ASR load module failed";
    return nullptr;
  }
  napi_value func = nullptr;
  if (napi_get_named_property(env, module, "createEngine", &func) != napi_ok) {
    LOG(ERROR) << "ASR get createEngine failed";
    return nullptr;
  }
  // CreateEngineParams { language, online, extraParams.recognizerMode }.
  napi_value params = nullptr;
  napi_create_object(env, &params);
  SetStringProp(env, params, "language", lang.empty() ? kDefaultSupportedLang : lang);
  SetInt32Prop(env, params, "online", kOfflineMode);
  napi_value extraParams = nullptr;
  napi_create_object(env, &extraParams);
  SetStringProp(env, extraParams, "recognizerMode", kRecognizerModeLong);
  napi_set_named_property(env, params, "extraParams", extraParams);

  SetCurrentId(nweb);
  napi_value callback = nullptr;
  // The session id travels with the callback (napi data) instead of being read
  // back from the process-wide current_id_ when the callback runs: a late
  // completion for an aborted session must not be attributed to whichever
  // session happens to be current at that moment.
  if (napi_create_function(env, "createEngine", NAPI_AUTO_LENGTH,
                           CreateEngineCallback,
                           reinterpret_cast<void*>(static_cast<intptr_t>(nweb)),
                           &callback) != napi_ok) {
    LOG(ERROR) << "ASR create callback failed";
    return nullptr;
  }
  napi_value argv[2] = {params, callback};
  if (napi_call_function(env, nullptr, func, 2, argv, nullptr) != napi_ok) {
    LOG(ERROR) << "ASR call createEngine failed";
    return nullptr;
  }
  return callback;
}

napi_value ArktsSpeechRecognizerAdapter::CreateEngineCallback(
    napi_env env,
    napi_callback_info info) {
  size_t argc = 2;
  napi_value argv[2] = {nullptr};
  void* data = nullptr;
  if (napi_get_cb_info(env, info, &argc, argv, nullptr, &data) != napi_ok ||
      argc != 2) {
    LOG(ERROR) << "ASR CreateEngineCallback bad args";
    return nullptr;
  }
  int nweb = data != nullptr
                 ? static_cast<int>(reinterpret_cast<intptr_t>(data))
                 : GetInstance().GetCurrentId();
  // argv[0] = business error (undefined/null on success), argv[1] = engine.
  napi_valuetype errType = napi_undefined;
  napi_typeof(env, argv[0], &errType);
  if (errType != napi_undefined && errType != napi_null) {
    LOG(ERROR) << "ASR createEngine returned business error, nweb:" << nweb;
    {
      std::lock_guard<std::mutex> lck(GetInstance().mtx_);
      GetInstance().engine_creating_ = false;
    }
    if (nweb >= 0) {
      // Do not overwrite a stop()/abort() that landed during createEngine:
      // FINISHING must stay FINISHING so the loop completes it locally, and
      // CANCELLING must stay CANCELLING so the kit session is cancelled.
      GetInstance().TransitionFrom(nweb, AsrState::WAIT_ENGINE_CALLBACK,
                                   AsrState::ERROR);
    }
    return nullptr;
  }
  napi_ref ref = nullptr;
  if (napi_create_reference(env, argv[1], 1, &ref) != napi_ok) {
    LOG(ERROR) << "ASR create engine reference failed";
    {
      std::lock_guard<std::mutex> lck(GetInstance().mtx_);
      GetInstance().engine_creating_ = false;
    }
    if (nweb >= 0) {
      GetInstance().TransitionFrom(nweb, AsrState::WAIT_ENGINE_CALLBACK,
                                   AsrState::ERROR);
    }
    return nullptr;
  }
  // Cache the engine ref for the whole process and clear the creation guard.
  // TransitionTo also locks mtx_; since std::mutex is non-recursive, the state
  // transition must happen outside this lock_guard scope to avoid a deadlock
  // that freezes the Ark runtime thread.
  {
    std::lock_guard<std::mutex> lck(GetInstance().mtx_);
    GetInstance().persistent_engine_ref_ = ref;
    GetInstance().engine_creating_ = false;
  }
  if (nweb < 0) {
    // The engine is cached; only the requesting session is gone. The next
    // session reuses it.
    LOG(WARNING) << "ASR create engine callback: no current session";
    return nullptr;
  }
  // A stop()/abort() may have landed while createEngine was in flight: the
  // state is already FINISHING/CANCELLING. Keep it instead of overwriting it
  // with ENGINE_OK, which would restart a session the user already ended.
  if (GetInstance().TransitionFrom(nweb, AsrState::WAIT_ENGINE_CALLBACK,
                                   AsrState::ENGINE_OK)) {
    LOG(INFO) << "ASR engine ready, nweb:" << nweb;
  } else {
    LOG(INFO) << "ASR engine ready but session moved on, nweb:" << nweb;
  }
  return nullptr;
}

napi_value ArktsSpeechRecognizerAdapter::SetListener(napi_env env,
                                                     napi_value engine,
                                                     int nweb) {
  if (!engine) {
    return nullptr;
  }
  napi_value func = nullptr;
  napi_status status =
      napi_get_named_property(env, engine, "setListener", &func);
  if (status != napi_ok) {
    LOG(ERROR) << "ASR get setListener failed, status:" << status;
    return nullptr;
  }
  napi_value listener = nullptr;
  napi_create_object(env, &listener);
  if (NapiRecognitionListener::DefineProperties(env, &listener) != napi_ok) {
    LOG(ERROR) << "ASR DefineProperties failed";
    return nullptr;
  }
  status = napi_call_function(env, engine, func, 1, &listener, nullptr);
  if (status != napi_ok) {
    LOG(ERROR) << "ASR call setListener failed, status:" << status;
    return nullptr;
  }
  return listener;
}

napi_value ArktsSpeechRecognizerAdapter::GetEngine(napi_env env, napi_ref ref) {
  if (!ref) {
    return nullptr;
  }
  napi_value engine = nullptr;
  if (napi_get_reference_value(env, ref, &engine) != napi_ok) {
    return nullptr;
  }
  return engine;
}

bool ArktsSpeechRecognizerAdapter::StartListening(napi_env env,
                                                  napi_value engine,
                                                  int nweb,
                                                  const std::string& session_id,
                                                  const AsrAudioInfo& info) {
  if (!engine) {
    return false;
  }
  napi_value func = nullptr;
  napi_status status =
      napi_get_named_property(env, engine, "startListening", &func);
  if (status != napi_ok) {
    LOG(ERROR) << "ASR get startListening failed, status:" << status;
    return false;
  }
  // StartParams { sessionId, audioInfo, extraParams.recognitionMode }.
  napi_value params = nullptr;
  napi_create_object(env, &params);
  SetStringProp(env, params, "sessionId", session_id);

  napi_value audioInfo = nullptr;
  napi_create_object(env, &audioInfo);
  SetStringProp(env, audioInfo, "audioType", info.audioType);
  SetInt32Prop(env, audioInfo, "sampleRate", info.sampleRate);
  SetInt32Prop(env, audioInfo, "sampleBit", info.sampleBit);
  SetInt32Prop(env, audioInfo, "soundChannel", info.soundChannel);
  napi_set_named_property(env, params, "audioInfo", audioInfo);

  napi_value extra = nullptr;
  napi_create_object(env, &extra);
  SetInt32Prop(env, extra, "recognitionMode", kRecognitionModeWriteAudio);
  SetInt32Prop(env, extra, "maxAudioDuration", kLongMaxAudioDurationMs);
  napi_set_named_property(env, params, "extraParams", extra);
  // Record sessionId <-> nweb routing for kit callbacks.
  {
    std::lock_guard<std::mutex> lck(mtx_);
    sessions_[nweb] = session_id;
    sessionNweb_[session_id] = nweb;
  }
  status = napi_call_function(env, engine, func, 1, &params, nullptr);
  if (status != napi_ok) {
    LOG(ERROR) << "ASR call startListening failed, status:" << status;
    return false;
  }
  return true;
}

bool ArktsSpeechRecognizerAdapter::WriteAudio(napi_env env,
                                              napi_value engine,
                                              const std::string& session_id,
                                              const uint8_t* data,
                                              size_t size) {
  if (!engine || !data || size == 0) {
    return false;
  }
  napi_value func = nullptr;
  napi_status status =
      napi_get_named_property(env, engine, "writeAudio", &func);
  if (status != napi_ok) {
    LOG(ERROR) << "ASR get writeAudio failed, status:" << status;
    return false;
  }
  napi_value jsSessionId = nullptr;
  napi_create_string_utf8(env, session_id.c_str(), session_id.size(),
                          &jsSessionId);
  // Build a Uint8Array view over a fresh ArrayBuffer for the PCM chunk.
  napi_value arraybuffer = nullptr;
  void* dst = nullptr;
  status = napi_create_arraybuffer(env, size, &dst, &arraybuffer);
  if (status != napi_ok || !dst) {
    LOG(ERROR) << "ASR writeAudio arraybuffer failed, status:" << status;
    return false;
  }
  if (memcpy_s(dst, size, data, size) != EOK) {
    LOG(ERROR) << "ASR writeAudio copy failed, size:" << size;
    return false;
  }
  napi_value uint8array = nullptr;
  status = napi_create_typedarray(env, napi_uint8_array, size, arraybuffer, 0,
                                  &uint8array);
  if (status != napi_ok) {
    LOG(ERROR) << "ASR writeAudio typedarray failed, status:" << status;
    return false;
  }
  napi_value argv[2] = {jsSessionId, uint8array};
  status = napi_call_function(env, engine, func, 2, argv, nullptr);
  if (status != napi_ok) {
    LOG(WARNING) << "ASR call writeAudio failed, status:" << status;
    return false;
  }
  return true;
}

bool ArktsSpeechRecognizerAdapter::Finish(napi_env env,
                                          napi_value engine,
                                          const std::string& session_id) {
  if (!engine) {
    return false;
  }
  napi_value func = nullptr;
  if (napi_get_named_property(env, engine, "finish", &func) != napi_ok) {
    return false;
  }
  napi_value jsSessionId = nullptr;
  napi_create_string_utf8(env, session_id.c_str(), session_id.size(),
                          &jsSessionId);
  return napi_call_function(env, engine, func, 1, &jsSessionId, nullptr) ==
         napi_ok;
}

bool ArktsSpeechRecognizerAdapter::Cancel(napi_env env,
                                          napi_value engine,
                                          const std::string& session_id) {
  if (!engine) {
    return false;
  }
  napi_value func = nullptr;
  if (napi_get_named_property(env, engine, "cancel", &func) != napi_ok) {
    return false;
  }
  napi_value jsSessionId = nullptr;
  napi_create_string_utf8(env, session_id.c_str(), session_id.size(),
                          &jsSessionId);
  return napi_call_function(env, engine, func, 1, &jsSessionId, nullptr) ==
         napi_ok;
}

void ArktsSpeechRecognizerAdapter::Shutdown(napi_env env, napi_value engine) {
  if (!engine) {
    return;
  }
  napi_value func = nullptr;
  if (napi_get_named_property(env, engine, "shutdown", &func) != napi_ok) {
    return;
  }
  napi_call_function(env, engine, func, 0, nullptr, nullptr);
}

bool ArktsSpeechRecognizerAdapter::ListLanguages(
    napi_env env,
    napi_value engine,
    std::vector<std::string>* out) {
  if (!engine || !out) {
    return false;
  }
  out->clear();
  napi_value func = nullptr;
  if (napi_get_named_property(env, engine, "listLanguages", &func) != napi_ok) {
    return false;
  }
  // LanguageQuery { sessionId, extraParams.online }.
  napi_value params = nullptr;
  napi_create_object(env, &params);
  SetStringProp(env, params, "sessionId",
                "arkweb-asr-lang-" + std::to_string(count_++));
  napi_value extra = nullptr;
  napi_create_object(env, &extra);
  SetInt32Prop(env, extra, "online", kOfflineMode);
  napi_set_named_property(env, params, "extraParams", extra);

  napi_value callback = nullptr;
  napi_create_function(env, "listLanguages", NAPI_AUTO_LENGTH,
                       ListLanguagesCallback, nullptr, &callback);
  napi_value argv[2] = {params, callback};
  if (napi_call_function(env, engine, func, 2, argv, nullptr) != napi_ok) {
    return false;
  }
  return true;
}

napi_value ArktsSpeechRecognizerAdapter::ListLanguagesCallback(
    napi_env env,
    napi_callback_info info) {
  size_t argc = 2;
  napi_value argv[2] = {nullptr};
  if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok ||
      argc != 2) {
    return nullptr;
  }
  // argv[0] = error, argv[1] = Array<string>.
  napi_valuetype errType = napi_undefined;
  napi_typeof(env, argv[0], &errType);
  if (errType != napi_undefined && errType != napi_null) {
    LOG(ERROR) << "ASR listLanguages business error";
    return nullptr;
  }
  bool isArray = false;
  napi_is_array(env, argv[1], &isArray);
  if (!isArray) {
    return nullptr;
  }
  uint32_t length = 0;
  napi_get_array_length(env, argv[1], &length);
  LOG(INFO) << "ASR listLanguages count:" << length;
  return nullptr;
}

napi_status NapiRecognitionListener::DefineProperties(napi_env env,
                                                      napi_value* object) {
  napi_property_descriptor properties[] = {
      DECLARE_NAPI_FUNCTION("onStart", NapiRecognitionListener::JS_OnStart),
      DECLARE_NAPI_FUNCTION("onEvent", NapiRecognitionListener::JS_OnEvent),
      DECLARE_NAPI_FUNCTION("onResult", NapiRecognitionListener::JS_OnResult),
      DECLARE_NAPI_FUNCTION("onComplete",
                            NapiRecognitionListener::JS_OnComplete),
      DECLARE_NAPI_FUNCTION("onError", NapiRecognitionListener::JS_OnError),
  };
  return napi_define_properties(
      env, *object, sizeof(properties) / sizeof(properties[0]), properties);
}

napi_value NapiRecognitionListener::JS_OnStart(napi_env env,
                                               napi_callback_info cbinfo) {
  size_t argc = 2;
  napi_value argv[2] = {nullptr};
  if (napi_get_cb_info(env, cbinfo, &argc, argv, nullptr, nullptr) != napi_ok ||
      argc < 1) {
    return nullptr;
  }
  std::string sessionId;
  if (!NapiParseString(env, argv[0], sessionId)) {
    return nullptr;
  }
  ArktsSpeechRecognizerAdapter::GetInstance().InvokeOnStart(sessionId);
  return nullptr;
}

napi_value NapiRecognitionListener::JS_OnEvent(napi_env env,
                                               napi_callback_info cbinfo) {
  size_t argc = 3;
  napi_value argv[3] = {nullptr};
  if (napi_get_cb_info(env, cbinfo, &argc, argv, nullptr, nullptr) != napi_ok ||
      argc < 2) {
    return nullptr;
  }
  std::string sessionId;
  int32_t eventCode = 0;
  if (!NapiParseString(env, argv[0], sessionId) ||
      !NapiParseInt32(env, argv[1], eventCode)) {
    return nullptr;
  }
  ArktsSpeechRecognizerAdapter::GetInstance().InvokeOnEvent(sessionId,
                                                            eventCode);
  return nullptr;
}

napi_value NapiRecognitionListener::JS_OnResult(napi_env env,
                                                napi_callback_info cbinfo) {
  size_t argc = 2;
  napi_value argv[2] = {nullptr};
  if (napi_get_cb_info(env, cbinfo, &argc, argv, nullptr, nullptr) != napi_ok ||
      argc < 2) {
    return nullptr;
  }
  std::string sessionId;
  if (!NapiParseString(env, argv[0], sessionId)) {
    return nullptr;
  }
  // argv[1] = SpeechRecognitionResult { isFinal, isLast, result }.
  AsrRecognitionResult result;
  napi_value tmp = nullptr;
  bool b = false;
  if (napi_get_named_property(env, argv[1], "isFinal", &tmp) == napi_ok &&
      NapiParseBool(env, tmp, b)) {
    result.isFinal = b;
  }
  if (napi_get_named_property(env, argv[1], "isLast", &tmp) == napi_ok &&
      NapiParseBool(env, tmp, b)) {
    result.isLast = b;
  }
  if (napi_get_named_property(env, argv[1], "result", &tmp) == napi_ok) {
    NapiParseString(env, tmp, result.text);
  }
  ArktsSpeechRecognizerAdapter::GetInstance().InvokeOnResult(sessionId, result);
  return nullptr;
}

napi_value NapiRecognitionListener::JS_OnComplete(napi_env env,
                                                  napi_callback_info cbinfo) {
  size_t argc = 2;
  napi_value argv[2] = {nullptr};
  if (napi_get_cb_info(env, cbinfo, &argc, argv, nullptr, nullptr) != napi_ok ||
      argc < 1) {
    return nullptr;
  }
  std::string sessionId;
  if (!NapiParseString(env, argv[0], sessionId)) {
    return nullptr;
  }
  ArktsSpeechRecognizerAdapter::GetInstance().InvokeOnComplete(sessionId);
  return nullptr;
}

napi_value NapiRecognitionListener::JS_OnError(napi_env env,
                                               napi_callback_info cbinfo) {
  size_t argc = 3;
  napi_value argv[3] = {nullptr};
  if (napi_get_cb_info(env, cbinfo, &argc, argv, nullptr, nullptr) != napi_ok ||
      argc < 2) {
    return nullptr;
  }
  std::string sessionId;
  int32_t code = 0;
  if (!NapiParseString(env, argv[0], sessionId) ||
      !NapiParseInt32(env, argv[1], code)) {
    return nullptr;
  }
  LOG(INFO) << "ASR onError sessionId:" << sessionId << " code:" << code;
  ArktsSpeechRecognizerAdapter::GetInstance().InvokeOnError(sessionId, code);
  return nullptr;
}

void ArktsSpeechRecognizerAdapter::TransitionTo(int nweb, AsrState next) {
  std::lock_guard<std::mutex> lck(mtx_);
  state_[nweb] = next;
}

bool ArktsSpeechRecognizerAdapter::TransitionFrom(int nweb,
                                                  AsrState expected,
                                                  AsrState next) {
  std::lock_guard<std::mutex> lck(mtx_);
  auto it = state_.find(nweb);
  if (it == state_.end() || it->second != expected) {
    return false;
  }
  it->second = next;
  return true;
}

AsrState ArktsSpeechRecognizerAdapter::GetState(int nweb) {
  std::lock_guard<std::mutex> lck(mtx_);
  auto it = state_.find(nweb);
  return it == state_.end() ? AsrState::NONE : it->second;
}

void ArktsSpeechRecognizerAdapter::Exit(int nweb) {
  std::lock_guard<std::mutex> lck(mtx_);
  exit_[nweb] = true;
}

bool ArktsSpeechRecognizerAdapter::IsExit(int nweb) {
  std::lock_guard<std::mutex> lck(mtx_);
  auto it = exit_.find(nweb);
  return it == exit_.end() ? true : it->second;
}

void ArktsSpeechRecognizerAdapter::EraseNweb(int nweb) {
  std::string sessionId;
  {
    std::lock_guard<std::mutex> lck(mtx_);
    auto sit = sessions_.find(nweb);
    if (sit != sessions_.end()) {
      sessionId = sit->second;
      sessionNweb_.erase(sessionId);
    }
    sessions_.erase(nweb);
    state_.erase(nweb);
    exit_.erase(nweb);
    listeners_.erase(nweb);
    audioBuffer_.erase(nweb);
    engineRef_.erase(nweb);
  }
}

void ArktsSpeechRecognizerAdapter::RegisterListener(
    int nweb,
    std::shared_ptr<AsrListener> listener) {
  std::lock_guard<std::mutex> lck(mtx_);
  listeners_[nweb] = std::move(listener);
}

void ArktsSpeechRecognizerAdapter::UnregisterListener(int nweb) {
  std::lock_guard<std::mutex> lck(mtx_);
  listeners_.erase(nweb);
}

std::shared_ptr<AsrListener> ArktsSpeechRecognizerAdapter::GetListener(
    int nweb) {
  std::lock_guard<std::mutex> lck(mtx_);
  auto it = listeners_.find(nweb);
  return it == listeners_.end() ? nullptr : it->second;
}

std::string ArktsSpeechRecognizerAdapter::GetSessionId(int nweb) {
  std::lock_guard<std::mutex> lck(mtx_);
  auto it = sessions_.find(nweb);
  return it == sessions_.end() ? std::string() : it->second;
}

void ArktsSpeechRecognizerAdapter::SetCurrentId(int nweb) {
  std::lock_guard<std::mutex> lck(mtx_);
  current_id_ = nweb;
}

int ArktsSpeechRecognizerAdapter::GetCurrentId() {
  std::lock_guard<std::mutex> lck(mtx_);
  return current_id_;
}

int ArktsSpeechRecognizerAdapter::NwebForSession(
    const std::string& session_id) {
  std::lock_guard<std::mutex> lck(mtx_);
  auto it = sessionNweb_.find(session_id);
  return it == sessionNweb_.end() ? -1 : it->second;
}

std::shared_ptr<AsrListener>
ArktsSpeechRecognizerAdapter::ListenerForSessionLocked(
    const std::string& session_id) {
  auto sit = sessionNweb_.find(session_id);
  if (sit == sessionNweb_.end()) {
    return nullptr;
  }
  auto lit = listeners_.find(sit->second);
  return (lit != listeners_.end()) ? lit->second : nullptr;
}

// Every InvokeOnXxx resolves the listener and takes a strong reference to it
// under mtx_, then invokes it with the lock released. The shared_ptr copy is
// what makes engine teardown safe: UnregisterListener/EraseNweb may drop the
// registry entry at any moment, but an in-flight call keeps the object alive
// until it returns. No lock is held across the call, so a listener may call
// back into the adapter.
void ArktsSpeechRecognizerAdapter::InvokeOnStart(
    const std::string& session_id) {
  std::shared_ptr<AsrListener> listener;
  {
    std::lock_guard<std::mutex> lck(mtx_);
    listener = ListenerForSessionLocked(session_id);
  }
  if (listener) {
    listener->OnStart(session_id);
  }
}

void ArktsSpeechRecognizerAdapter::InvokeOnEvent(const std::string& session_id,
                                                 int event_code) {
  std::shared_ptr<AsrListener> listener;
  {
    std::lock_guard<std::mutex> lck(mtx_);
    listener = ListenerForSessionLocked(session_id);
  }
  if (listener) {
    listener->OnEvent(session_id, event_code);
  }
}

void ArktsSpeechRecognizerAdapter::InvokeOnResult(
    const std::string& session_id,
    const AsrRecognitionResult& result) {
  std::shared_ptr<AsrListener> listener;
  {
    std::lock_guard<std::mutex> lck(mtx_);
    listener = ListenerForSessionLocked(session_id);
  }
  if (listener) {
    listener->OnResult(session_id, result);
  }
}

void ArktsSpeechRecognizerAdapter::InvokeOnComplete(
    const std::string& session_id) {
  std::shared_ptr<AsrListener> listener;
  {
    std::lock_guard<std::mutex> lck(mtx_);
    listener = ListenerForSessionLocked(session_id);
  }
  if (listener) {
    listener->OnComplete(session_id);
  }
}

void ArktsSpeechRecognizerAdapter::InvokeOnError(const std::string& session_id,
                                                 int32_t error_code) {
  std::shared_ptr<AsrListener> listener;
  {
    std::lock_guard<std::mutex> lck(mtx_);
    listener = ListenerForSessionLocked(session_id);
  }
  if (listener) {
    listener->OnError(session_id, MapErrorCode(error_code));
  }
}

void ArktsSpeechRecognizerAdapter::EnqueueAudio(int nweb,
                                                const uint8_t* data,
                                                size_t size) {
  if (!data || size == 0) {
    return;
  }
  std::lock_guard<std::mutex> lck(mtx_);
  audioBuffer_[nweb].insert(audioBuffer_[nweb].end(), data, data + size);
}

bool ArktsSpeechRecognizerAdapter::TakeAudioChunk(int nweb,
                                                  std::vector<uint8_t>* out) {
  std::lock_guard<std::mutex> lck(mtx_);
  auto it = audioBuffer_.find(nweb);
  if (it == audioBuffer_.end() || it->second.size() < kWriteAudioChunkBytes) {
    return false;
  }
  out->assign(it->second.begin(), it->second.begin() + kWriteAudioChunkBytes);
  it->second.erase(it->second.begin(),
                   it->second.begin() + kWriteAudioChunkBytes);
  return true;
}

size_t ArktsSpeechRecognizerAdapter::GetPendingAudioBytes(int nweb) {
  std::lock_guard<std::mutex> lck(mtx_);
  auto it = audioBuffer_.find(nweb);
  return it == audioBuffer_.end() ? 0 : it->second.size();
}

AsrWebError ArktsSpeechRecognizerAdapter::MapErrorCode(int32_t code) {
  switch (code) {
    case 1002200012:  // no microphone permission
      return AsrWebError::kNotAllowed;
    case 1002200001:  // create engine failed
    case 1002200006:  // engine busy
    case 1002200007:  // engine not initialized
    case 1002200008:  // engine being destroyed
      return AsrWebError::kServiceNotAllowed;
    default:  // 401 / 0002 / 0003 / 0004 / 0005 / 0009 / 0010 / 0011 / unknown
      return AsrWebError::kNetwork;
  }
}

bool ArktsSpeechRecognizerAdapter::EnsurePersistentEnv() {
  if (persistent_env_) {
    return true;
  }
  LOG(INFO) << "ASR EnsurePersistentEnv creating ark runtime tid:" << gettid();
  napi_status rt_ret = napi_create_ark_runtime(&persistent_env_);
  LOG(INFO) << "ASR EnsurePersistentEnv ret:" << rt_ret
            << " env:" << persistent_env_ << " tid:" << gettid();
  if (rt_ret != napi_ok || !persistent_env_) {
    LOG(ERROR) << "ASR create ark runtime failed";
    persistent_env_ = nullptr;
    return false;
  }
  return true;
}

napi_env ArktsSpeechRecognizerAdapter::GetPersistentEnv() {
  return persistent_env_;
}

napi_ref ArktsSpeechRecognizerAdapter::GetPersistentEngineRef() {
  std::lock_guard<std::mutex> lck(mtx_);
  return persistent_engine_ref_;
}

void ArktsSpeechRecognizerAdapter::SetPersistentEngineRef(napi_ref ref) {
  std::lock_guard<std::mutex> lck(mtx_);
  persistent_engine_ref_ = ref;
}

bool ArktsSpeechRecognizerAdapter::EnsureEngineForSession(
    int nweb,
    const std::string& lang) {
  // Reuse the process-wide engine once createEngine has succeeded.
  if (GetPersistentEngineRef() != nullptr) {
    TransitionTo(nweb, AsrState::ENGINE_OK);
    return true;
  }
  // No engine yet — issue createEngine exactly once. The guard is cleared by
  // every terminal path (callback success/error and synchronous failure), so a
  // failed creation never blocks the sessions that follow.
  {
    std::lock_guard<std::mutex> lck(mtx_);
    if (engine_creating_) {
      LOG(WARNING) << "ASR EnsureEngineForSession already creating nweb:"
                   << nweb;
      return false;
    }
    engine_creating_ = true;
  }
  // Set WAIT_ENGINE_CALLBACK *before* the call: the kit may invoke the
  // callback synchronously, and a later TransitionTo would overwrite the
  // callback's terminal state.
  TransitionTo(nweb, AsrState::WAIT_ENGINE_CALLBACK);
  if (CreateEngine(GetPersistentEnv(), nweb, lang) == nullptr) {
    // Synchronous failure (module load / napi call); no callback will arrive.
    {
      std::lock_guard<std::mutex> lck(mtx_);
      engine_creating_ = false;
    }
    LOG(ERROR) << "ASR EnsureEngineForSession createEngine failed nweb:"
               << nweb;
    TransitionTo(nweb, AsrState::ERROR);
    return false;
  }
  return true;
}

void ArktsSpeechRecognizerAdapter::Process(int nweb, const std::string& lang) {
  LOG(INFO) << "ASR Process ENTER nweb:" << nweb << " lang:" << lang
            << " tid:" << gettid();

  // The Ark runtime survives across sessions: the kit's engine object is
  // bound to the env that created it, so a fresh runtime cannot use an engine
  // created earlier (and a reused runtime cannot use an engine created in a
  // destroyed runtime). Only per-session state is created here.
  if (!EnsurePersistentEnv()) {
    std::shared_ptr<AsrListener> listener = GetListener(nweb);
    if (listener) {
      listener->OnError(/*sessionId=*/"", AsrWebError::kServiceNotAllowed);
    }
    EraseNweb(nweb);
    return;
  }
  napi_env env = GetPersistentEnv();

  std::string sessionId = "arkweb-asr-" + std::to_string(count_++);
  // abort()/stop() can reach the engine after this task was posted but before
  // the worker picks it up: EndRecognition() sets CANCELLING and the engine
  // destructor sets Exit(). Overwriting them here would discard that request
  // and run a zombie session whose kit session is never cancelled and whose
  // loop never returns, blocking the single worker for good. No kit session
  // exists yet in that window, so dropping the routing is the whole cleanup.
  bool pre_terminated = false;
  // A stop() can land in the same window: the Web FSM has already moved to
  // WAITING_FINAL_RESULT, so the kit session must not be started, but the
  // session still needs a terminal event. Keep FINISHING so the loop below
  // completes it locally.
  bool pre_finished = false;
  {
    std::lock_guard<std::mutex> lck(mtx_);
    auto exit_it = exit_.find(nweb);
    auto state_it = state_.find(nweb);
    pre_terminated =
        (exit_it != exit_.end() && exit_it->second) ||
        (state_it != state_.end() && state_it->second == AsrState::CANCELLING);
    pre_finished =
        state_it != state_.end() && state_it->second == AsrState::FINISHING;
    if (!pre_terminated) {
      sessions_[nweb] = sessionId;
      sessionNweb_[sessionId] = nweb;
      exit_[nweb] = false;
    }
  }
  if (pre_terminated) {
    LOG(INFO) << "ASR Process skip: aborted before start nweb:" << nweb;
    EraseNweb(nweb);
    return;
  }
  if (!pre_finished) {
    TransitionTo(nweb, AsrState::START);
  }

  int loop_count = 0;
  // True once startListening() succeeded. A stop() that was set before that
  // point must complete locally instead of calling finish() on a kit session
  // that was never created.
  bool listening_started = false;
  // Log the backlog warning once per crossing, not every 20ms.
  bool backlog_warned = false;
  // Enter the body even after Exit() if the state is still CANCELLING: the
  // engine destructor (or abort) issues TransitionTo(CANCELLING) + Exit()
  // together, and Exit() alone would kill the loop at this check BEFORE the
  // CANCELLING branch could call Cancel() — leaking the kit session (leaked
  // sessions keep the kit engine busy: 1002200006/1002200010 on all later
  // sessions). The CANCELLING branch cancels, transitions to NONE and calls
  // Exit() again, so this loop terminates normally.
  while (!IsExit(nweb) || GetState(nweb) == AsrState::CANCELLING) {
    // One handle scope per tick, opened here and closed at the end of this
    // iteration (below napi_run_event_loop). The env is process-wide, so a
    // single scope for the whole session would keep every napi_value allocated
    // by the 20ms writeAudio path (and by kit callbacks pumped below) alive
    // until the session ends — unbounded growth on long sessions.
    napi_handle_scope tick_scope = nullptr;
    if (napi_open_handle_scope(env, &tick_scope) != napi_ok) {
      LOG(ERROR) << "ASR open handle scope failed, ending session nweb:"
                 << nweb;
      tick_scope = nullptr;
      std::shared_ptr<AsrListener> listener = GetListener(nweb);
      if (listener) {
        listener->OnError(sessionId, AsrWebError::kServiceNotAllowed);
      }
      TransitionTo(nweb, AsrState::NONE);
      Exit(nweb);
      break;
    }
    napi_ref engine_ref = GetPersistentEngineRef();
    switch (GetState(nweb)) {
      case AsrState::START:
        // Issue createEngine for this session (see EnsureEngineForSession).
        EnsureEngineForSession(nweb, lang);
        break;
      case AsrState::ENGINE_OK: {
        napi_value engine = GetEngine(env, engine_ref);
        // A stop()/abort() may have landed during SetListener:
        // TransitionFrom keeps it instead of overwriting it.
        if (SetListener(env, engine, nweb) != nullptr) {
          TransitionFrom(nweb, AsrState::ENGINE_OK, AsrState::LISTENER);
        } else {
          TransitionFrom(nweb, AsrState::ENGINE_OK, AsrState::ERROR);
        }
        break;
      }
      case AsrState::LISTENER: {
        napi_value engine = GetEngine(env, engine_ref);
        if (StartListening(env, engine, nweb, sessionId, AsrAudioInfo{})) {
          listening_started = true;
          // If stop()/abort() won the race, leave FINISHING/CANCELLING alone:
          // the next tick finishes or cancels the session that just started.
          TransitionFrom(nweb, AsrState::LISTENER, AsrState::LISTENING);
        } else {
          TransitionFrom(nweb, AsrState::LISTENER, AsrState::ERROR);
        }
        break;
      }
      case AsrState::LISTENING: {
        std::string sid = GetSessionId(nweb);
        std::vector<uint8_t> chunk;
        napi_value engine = GetEngine(env, engine_ref);
        if (engine == nullptr) {
          LOG(ERROR) << "ASR listen: engine unavailable nweb:" << nweb;
          TransitionFrom(nweb, AsrState::LISTENING, AsrState::ERROR);
          break;
        }
        if (!sid.empty()) {
          // Drain several chunks per tick: one 640B chunk per (20ms + work)
          // tick is slower than the 32KB/s producer, so a single chunk per
          // tick would leave a backlog that grows for the whole session.
          for (int i = 0; i < kMaxChunksPerTick; ++i) {
            if (!TakeAudioChunk(nweb, &chunk)) {
              break;
            }
            if (!WriteAudio(env, engine, sid, chunk.data(), chunk.size())) {
              // The kit session is gone or the call failed: no further audio
              // can reach it. End the session deterministically instead of
              // waiting for a callback that will not come.
              LOG(ERROR) << "ASR writeAudio failed, ending session nweb:"
                         << nweb << " sid:" << sid;
              TransitionFrom(nweb, AsrState::LISTENING, AsrState::ERROR);
              break;
            }
          }
          size_t pending = GetPendingAudioBytes(nweb);
          if (pending > kMaxPendingAudioBytes) {
            if (!backlog_warned) {
              LOG(WARNING) << "ASR audio backlog nweb:" << nweb
                           << " bytes:" << pending;
              backlog_warned = true;
            }
          } else {
            backlog_warned = false;
          }
        }
        break;
      }
      case AsrState::FINISHING: {
        // Web stop(): finalize the audio stream and wait for onComplete.
        // Move off FINISHING once (CAS) so a concurrent abort still wins and
        // the branch is not re-entered.
        if (!TransitionFrom(nweb, AsrState::FINISHING, AsrState::NONE)) {
          break;
        }
        std::string sid = GetSessionId(nweb);
        napi_value engine = GetEngine(env, engine_ref);
        if (listening_started && engine != nullptr && !sid.empty()) {
          Finish(env, engine, sid);
        } else {
          // stop() beat the engine startup: the kit has no session to finish,
          // and calling finish() would fail (and a pending exception would
          // strand the loop in NONE). Complete locally so the Web layer still
          // gets onend, then exit.
          LOG(INFO) << "ASR stop before start, completing locally nweb:"
                    << nweb;
          std::shared_ptr<AsrListener> listener = GetListener(nweb);
          if (listener) {
            listener->OnComplete(sessionId);
          }
          Exit(nweb);
        }
        break;
      }
      case AsrState::WAIT_ENGINE_CALLBACK:
        break;
      case AsrState::CANCELLING: {
        // Web abort(): drop session routing FIRST so any late kit result/error
        // pumped before the loop exits cannot reach the listener then cancel.
        // The sid must come from the adapter registry, not the loop-local copy.
        // Read + clear the session routing under one lock so a kit callback
        // racing in between cannot re-register a stale sid.
        std::string sid;
        {
          std::lock_guard<std::mutex> lck(mtx_);
          auto sit = sessions_.find(nweb);
          if (sit != sessions_.end()) {
            sid = sit->second;
            sessionNweb_.erase(sid);
            sessions_.erase(sit);
          }
        }
        napi_value engine = GetEngine(env, engine_ref);
        if (engine != nullptr && !sid.empty()) {
          LOG(INFO) << "ASR cancel nweb:" << nweb << " sid:" << sid;
          Cancel(env, engine, sid);
        } else {
          LOG(WARNING) << "ASR cancel nweb:" << nweb << " skipped: no"
                       << (sid.empty() ? " session" : " engine");
        }
        TransitionTo(nweb, AsrState::NONE);
        Exit(nweb);
        break;
      }
      case AsrState::ERROR: {
        std::shared_ptr<AsrListener> listener = GetListener(nweb);
        if (listener) {
          listener->OnError(sessionId, AsrWebError::kServiceNotAllowed);
        }
        TransitionTo(nweb, AsrState::NONE);
        Exit(nweb);
        break;
      }
      default:
        break;
    }
    napi_run_event_loop(env, napi_event_mode_nowait);
    if (tick_scope != nullptr) {
      napi_close_handle_scope(env, tick_scope);
      tick_scope = nullptr;
    }
    if (loop_count % 500 == 0) {  // ~every 10s at 20ms/tick
      LOG(INFO) << "ASR Process loop running nweb:" << nweb
                << " count:" << loop_count
                << " state:" << static_cast<int>(GetState(nweb));
    }
    loop_count++;
    std::this_thread::sleep_for(std::chrono::milliseconds(ASR_INTERVAL_MS));
  }

  // Only per-session state is dropped here. The runtime and the cached engine
  // intentionally survive (see EnsurePersistentEnv): destroying either after a
  // session makes the next session's createEngine return an object bound to a
  // dead env. They are released once, at browser teardown, from Finalize().
  EraseNweb(nweb);
  LOG(INFO) << "ASR Process exit nweb:" << nweb;
}
