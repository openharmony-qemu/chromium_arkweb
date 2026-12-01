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

#ifndef ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_SPEECH_OHOS_SPEECH_RECOGNITION_ENGINE_H_
#define ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_SPEECH_OHOS_SPEECH_RECOGNITION_ENGINE_H_

#include <memory>
#include <string>

#include "arkweb/ohos_adapter_ndk/arkts_adapter/arkts_speech_recognizer_adapter.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/single_thread_task_runner.h"
#include "content/browser/speech/speech_recognition_engine.h"
#include "content/public/browser/speech_recognition_session_config.h"

namespace content {

class OhosSpeechRecognitionEngine : public SpeechRecognitionEngine {
 public:
  explicit OhosSpeechRecognitionEngine(
      const SpeechRecognitionSessionConfig& config);
  ~OhosSpeechRecognitionEngine() override;

  void StartRecognition() override;
  void UpdateRecognitionContext(
      const media::SpeechRecognitionRecognitionContext& context) override;
  void EndRecognition() override;
  void TakeAudioChunk(const AudioChunk& data) override;
  void AudioChunksEnded() override;
  int GetDesiredAudioChunkDurationMs() const override;

 private:
  friend class OhosSpeechListenerProxy;

  void HandleStartOnIO(const std::string& session_id);
  void HandleEventOnIO(const std::string& session_id, int event_code);
  void HandleResultOnIO(bool is_final, const std::string& transcript);
  void HandleCompleteOnIO();
  void HandleErrorOnIO(AsrWebError error);
  // Delivers the final result held back by HandleResultOnIO once
  // SpeechRecognizerImpl has reached WAITING_FINAL_RESULT (AudioChunksEnded).
  void FlushPendingFinalOnIO();

  static bool IsSupportedLang(const std::string& lang);

  // Correlation key for the adapter's per-session state.
  int engine_id_ = -1;
  // BCP-47 language normalized to a kit locale, e.g. "zh-CN".
  std::string lang_;
  // True once at least one result arrived; turns a resultless onComplete into kNoMatch.
  bool got_result_ = false;
  // Dedicated worker thread for the Ark-runtime. The persistent napi_env is
  // thread-local, so every Process call must run on this same thread.
  static scoped_refptr<base::SingleThreadTaskRunner>& WorkerTaskRunner();
  scoped_refptr<base::SequencedTaskRunner> io_runner_;
  // Adapter-facing listener. A separate ref-counted object so the adapter can
  // keep it alive across a callback while this engine may be destructing.
  std::shared_ptr<AsrListener> listener_proxy_;
  // SpeechRecognitionSessionConfig.interim_results. When false the
  // page asked for final results only, so provisional (kit non-final) results
  // must not be forwarded: Blink does not filter them and
  // SpeechRecognizerImpl DCHECKs provisional_results_ in WAITING_FINAL_RESULT.
  bool interim_results_ = false;
  // Copied from SpeechRecognitionSessionConfig.continuous. In continuous mode
  // a kit final result ends only one clause, not the whole session, so
  // results are forwarded immediately.
  bool continuous_ = false;
  // Set by AudioChunksEnded(): the FSM has entered WAITING_FINAL_RESULT and
  // is ready to receive the final result.
  bool awaiting_final_ = false;
  // True once EndOfUtterance was requested for this session;
  // SpeechRecognizerImpl DCHECKs that it is signalled at most once.
  bool end_of_utterance_sent_ = false;
  // The final text held back while the FSM was still recognizing, and whether
  // such a result is waiting to be delivered.
  bool has_pending_final_ = false;
  std::string pending_final_text_;
  base::WeakPtrFactory<OhosSpeechRecognitionEngine> weak_factory_{this};
};

}  // namespace content

#endif  // ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_SPEECH_OHOS_SPEECH_RECOGNITION_ENGINE_H_
