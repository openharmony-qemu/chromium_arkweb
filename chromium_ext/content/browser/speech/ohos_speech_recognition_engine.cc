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

#include "arkweb/chromium_ext/content/browser/speech/ohos_speech_recognition_engine.h"

#include "arkweb/chromium_ext/content/browser/speech/ohos_speech_listener_proxy.h"

#include <memory>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "media/mojo/mojom/speech_recognition_error.mojom.h"
#include "media/mojo/mojom/speech_recognition_result.mojom.h"

namespace content {

namespace {

// AudioChunks to ~20ms, which the adapter re-chunks to exactly 640B.
constexpr int kDesiredChunkDurationMs = 20;
// Locales the bundled kit model can recognize. Add a row when a new model
// ships (e.g. "en-US" once the English model is available).
constexpr const char* kSupportedLocales[] = {"zh-CN"};
// Maps page/Accept-Language values onto a kit locale. Only aliases the model
// actually understands belong here; anything else is passed through unchanged
// and then rejected by IsSupportedLang (e.g. zh-TW/zh-Hant are not Mandarin).
struct LocaleAlias {
  const char* alias;   // lower-case BCP-47 tag
  const char* locale;  // value handed to the kit
};
constexpr LocaleAlias kLocaleAliases[] = {
    {"zh", "zh-CN"},
    {"zh-cn", "zh-CN"},
    {"zh-hans", "zh-CN"},
    {"zh-hans-cn", "zh-CN"},
    {"zh-sg", "zh-CN"}
};

std::string NormalizeLang(const std::string& lang) {
  if (lang.empty()) {
    return kSupportedLocales[0];
  }
  const std::string lower = base::ToLowerASCII(lang);
  for (const LocaleAlias& entry : kLocaleAliases) {
    if (lower == entry.alias) {
      return entry.locale;
    }
  }
  return lang;
}

int NextEngineId() {
  static int next = 1;
  return next++;
}

media::mojom::SpeechRecognitionErrorCode MapToMojomError(AsrWebError error) {
  switch (error) {
    case AsrWebError::kNoSpeech:
      return media::mojom::SpeechRecognitionErrorCode::kNoSpeech;
    case AsrWebError::kAborted:
      return media::mojom::SpeechRecognitionErrorCode::kAborted;
    case AsrWebError::kAudioCapture:
      return media::mojom::SpeechRecognitionErrorCode::kAudioCapture;
    case AsrWebError::kNetwork:
      return media::mojom::SpeechRecognitionErrorCode::kNetwork;
    case AsrWebError::kNotAllowed:
      return media::mojom::SpeechRecognitionErrorCode::kNotAllowed;
    case AsrWebError::kServiceNotAllowed:
      return media::mojom::SpeechRecognitionErrorCode::kServiceNotAllowed;
    case AsrWebError::kLanguageNotSupported:
      return media::mojom::SpeechRecognitionErrorCode::kLanguageNotSupported;
    case AsrWebError::kNoMatch:
      return media::mojom::SpeechRecognitionErrorCode::kNoMatch;
    case AsrWebError::kNone:
      return media::mojom::SpeechRecognitionErrorCode::kNone;
  }
  return media::mojom::SpeechRecognitionErrorCode::kNetwork;
}

}  // namespace

// Dedicated single thread for the Ark-runtime worker. The persistent napi_env
// is thread-local, so every Process call (across all sessions) must run on the
// same thread. DEDICATED mode ensures the thread (and its thread-local state)
// is not shared with other ThreadPool work.
scoped_refptr<base::SingleThreadTaskRunner>&
OhosSpeechRecognitionEngine::WorkerTaskRunner() {
  static base::NoDestructor<scoped_refptr<base::SingleThreadTaskRunner>> runner{
      base::ThreadPool::CreateSingleThreadTaskRunner(
          {base::MayBlock(), base::WithBaseSyncPrimitives(),
           base::TaskPriority::USER_BLOCKING,
           base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
          base::SingleThreadTaskRunnerThreadMode::DEDICATED)};
  return *runner;
}

OhosSpeechRecognitionEngine::OhosSpeechRecognitionEngine(
    const SpeechRecognitionSessionConfig& config)
    : engine_id_(NextEngineId()),
      lang_(NormalizeLang(config.language)),
      io_runner_(content::GetIOThreadTaskRunner({})),
      interim_results_(config.interim_results),
      continuous_(config.continuous) {
  LOG(INFO) << "ASR engine created id:" << engine_id_ << " lang:" << lang_
            << " interim:" << interim_results_ << " continuous:" << continuous_;
}

OhosSpeechRecognitionEngine::~OhosSpeechRecognitionEngine() {
  LOG(INFO) << "ASR engine destroy id:" << engine_id_;
  // Stop the adapter worker and drop the listener registration. Unregistering
  // is enough for lifetime safety: the adapter hands out a shared_ptr copy for
  // every callback (so an in-flight OhosSpeechListenerProxy stays alive) and
  // the proxy itself only posts tasks carrying this engine's WeakPtr, which
  // are dropped once ~OhosSpeechRecognitionEngine has run.
  // The persistent Ark runtime + cached kit engine are NOT destroyed here;
  // they survive across sessions so the next recognition can reuse them.
  ArktsSpeechRecognizerAdapter::GetInstance().UnregisterListener(engine_id_);
  listener_proxy_.reset();
  ArktsSpeechRecognizerAdapter::GetInstance().TransitionTo(
      engine_id_, AsrState::CANCELLING);
  ArktsSpeechRecognizerAdapter::GetInstance().Exit(engine_id_);
}

bool OhosSpeechRecognitionEngine::IsSupportedLang(const std::string& lang) {
  for (const char* locale : kSupportedLocales) {
    if (lang == locale) {
      return true;
    }
  }
  return false;
}

int OhosSpeechRecognitionEngine::GetDesiredAudioChunkDurationMs() const {
  return kDesiredChunkDurationMs;
}

void OhosSpeechRecognitionEngine::UpdateRecognitionContext(
    const media::SpeechRecognitionRecognitionContext& context) {
  // Arrives after StartRecognition in the current FSM order; the engine is
  // already created with the session language. Kept for future use.
  LOG(INFO) << "ASR UpdateRecognitionContext id:" << engine_id_;
}

void OhosSpeechRecognitionEngine::StartRecognition() {
  DCHECK_CURRENTLY_ON(BrowserThread::IO);
  LOG(INFO) << "ASR StartRecognition id:" << engine_id_ << " lang:" << lang_;
  if (!IsSupportedLang(lang_)) {
    media::mojom::SpeechRecognitionError error;
    error.code =
        media::mojom::SpeechRecognitionErrorCode::kLanguageNotSupported;
    error.details = media::mojom::SpeechAudioErrorDetails::kNone;
    delegate_->OnSpeechRecognitionEngineError(error);
    return;
  }
  got_result_ = false;
  awaiting_final_ = false;
  end_of_utterance_sent_ = false;
  has_pending_final_ = false;
  pending_final_text_.clear();
  listener_proxy_ = std::make_shared<OhosSpeechListenerProxy>(
      io_runner_, weak_factory_.GetWeakPtr());
  ArktsSpeechRecognizerAdapter::GetInstance().RegisterListener(engine_id_,
                                                               listener_proxy_);
  WorkerTaskRunner()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](int id, const std::string& lang) {
                       ArktsSpeechRecognizerAdapter::GetInstance().Process(
                           id, lang);
                     },
                     engine_id_, lang_));
}

void OhosSpeechRecognitionEngine::TakeAudioChunk(const AudioChunk& data) {
  DCHECK_CURRENTLY_ON(BrowserThread::IO);
  // AudioChunk is 16-bit PCM (S16LE) at the Web Speech fixed rate; AsString()
  // exposes the raw bytes the kit consumes.
  const std::string& pcm = data.AsString();
  if (pcm.empty()) {
    return;
  }
  ArktsSpeechRecognizerAdapter::GetInstance().EnqueueAudio(
      engine_id_, reinterpret_cast<const uint8_t*>(pcm.data()), pcm.size());
}

void OhosSpeechRecognitionEngine::AudioChunksEnded() {
  DCHECK_CURRENTLY_ON(BrowserThread::IO);
  LOG(INFO) << "ASR AudioChunksEnded (stop) id:" << engine_id_;
  // The FSM is entering WAITING_FINAL_RESULT, the only state that ends the
  // session on an engine result. A final the kit produced while we were still
  // recognizing can be delivered now; post it so the result arrives after the
  // state transition.
  awaiting_final_ = true;
  if (has_pending_final_) {
    io_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(&OhosSpeechRecognitionEngine::FlushPendingFinalOnIO,
                       weak_factory_.GetWeakPtr()));
  }
  // Web stop(): finalize the audio stream; the kit delivers the final result
  // then onComplete (which ends the worker loop).
  ArktsSpeechRecognizerAdapter::GetInstance().TransitionTo(engine_id_,
                                                           AsrState::FINISHING);
}

void OhosSpeechRecognitionEngine::EndRecognition() {
  DCHECK_CURRENTLY_ON(BrowserThread::IO);
  LOG(INFO) << "ASR EndRecognition (abort) id:" << engine_id_;
  // Web abort(): cancel the kit session and release; no further results.
  ArktsSpeechRecognizerAdapter::GetInstance().TransitionTo(
      engine_id_, AsrState::CANCELLING);
}

void OhosSpeechRecognitionEngine::HandleStartOnIO(
    const std::string& session_id) {
  DCHECK_CURRENTLY_ON(BrowserThread::IO);
  LOG(INFO) << "ASR OnStart id:" << engine_id_ << " sid:" << session_id;
}

void OhosSpeechRecognitionEngine::HandleEventOnIO(const std::string& session_id,
                                                  int event_code) {
  DCHECK_CURRENTLY_ON(BrowserThread::IO);
  LOG(INFO) << "ASR OnEvent id:" << engine_id_ << " code:" << event_code;
}

void OhosSpeechRecognitionEngine::HandleResultOnIO(
    bool is_final,
    const std::string& transcript) {
  DCHECK_CURRENTLY_ON(BrowserThread::IO);
  if (!delegate_) {
    return;
  }
  if (!is_final && !interim_results_) {
    // The page requested final results only. Blink does not filter provisional
    // results and SpeechRecognizerImpl DCHECKs provisional_results_ when one
    // arrives in WAITING_FINAL_RESULT, so drop them here.
    return;
  }
  if (is_final && !continuous_) {
    // The kit's final arrives while still RECOGNIZING, where it would be
    // treated as an intermediate result. Hold it and stop capturing; deliver
    // once AudioChunksEnded() reaches WAITING_FINAL_RESULT so the page sees
    // onspeechend/onaudioend before the final onresult.
    if (!transcript.empty()) {
      has_pending_final_ = true;
      pending_final_text_ = transcript;
    }
    if (!awaiting_final_ && has_pending_final_) {
      if (!end_of_utterance_sent_) {
        end_of_utterance_sent_ = true;
        LOG(INFO) << "ASR final held for utterance end id:" << engine_id_;
        delegate_->OnSpeechRecognitionEngineEndOfUtterance();
      }
      return;
    }
  }
  auto mojom_result = media::mojom::WebSpeechRecognitionResult::New();
  if (!transcript.empty()) {
    got_result_ = true;
    auto hypothesis = media::mojom::SpeechRecognitionHypothesis::New();
    hypothesis->utterance = base::UTF8ToUTF16(transcript);
    hypothesis->confidence = is_final ? 1.0 : 0.5;
    mojom_result->hypotheses.push_back(std::move(hypothesis));
  } else if (!got_result_) {
    auto hypothesis = media::mojom::SpeechRecognitionHypothesis::New();
    hypothesis->utterance = std::u16string();
    hypothesis->confidence = is_final ? 1.0 : 0.5;
    mojom_result->hypotheses.push_back(std::move(hypothesis));
  }
  // An empty transcript after a non-empty result means finish() flushed an
  // empty clause. Leave hypotheses empty: upstream then ends the session
  // without dispatching a page-visible result (ProcessFinalResult checks
  // results_are_empty).
  mojom_result->is_provisional = !is_final;  // provisional == interim result
  std::vector<media::mojom::WebSpeechRecognitionResultPtr> results;
  results.push_back(std::move(mojom_result));
  delegate_->OnSpeechRecognitionEngineResults(std::move(results));
  if (is_final) {
    has_pending_final_ = false;
    pending_final_text_.clear();
  }
}

void OhosSpeechRecognitionEngine::FlushPendingFinalOnIO() {
  DCHECK_CURRENTLY_ON(BrowserThread::IO);
  if (!has_pending_final_) {
    return;
  }
  LOG(INFO) << "ASR final flushed id:" << engine_id_;
  // Copy: HandleResultOnIO() clears the member when it delivers.
  std::string final_text = pending_final_text_;
  HandleResultOnIO(true, final_text);
}

void OhosSpeechRecognitionEngine::HandleCompleteOnIO() {
  DCHECK_CURRENTLY_ON(BrowserThread::IO);
  if (!delegate_) {
    return;
  }
  if (has_pending_final_) {
    // The session ends either way (kit-initiated completion, max duration); a
    // final held back for the utterance end must reach the page first.
    awaiting_final_ = true;
    // Copy: HandleResultOnIO() clears the member when it delivers.
    std::string final_text = pending_final_text_;
    HandleResultOnIO(true, final_text);
  }
  // End the Web Speech session by firing an engine error to drive the FSM to
  // STATE_ENDED. This covers user stop/abort and a kit-initiated completion:
  // one recognition is one kit session, so a completion the user did not ask
  // for still terminates the Web Speech session (there is no auto-restart).
  //  - kNoMatch if no result was produced (fires onerror + onend)
  //  - kNone if a result was produced (fires onend only)
  // This works regardless of the current FSM state (RECOGNIZING or
  // WAITING_FINAL_RESULT): EVENT_ENGINE_ERROR triggers Abort() which closes
  // audio, calls EndRecognition, fires OnRecognitionEnd, and returns
  // STATE_ENDED. Without this the FSM stays stuck — the kit's onComplete has
  // no side terminal event, so onend never fires and the JS layer
  // never re-enables the start button.
  media::mojom::SpeechRecognitionError error;
  error.code = got_result_ ? media::mojom::SpeechRecognitionErrorCode::kNone
                           : media::mojom::SpeechRecognitionErrorCode::kNoMatch;
  error.details = media::mojom::SpeechAudioErrorDetails::kNone;
  delegate_->OnSpeechRecognitionEngineError(error);
}

void OhosSpeechRecognitionEngine::HandleErrorOnIO(AsrWebError error) {
  DCHECK_CURRENTLY_ON(BrowserThread::IO);
  if (!delegate_) {
    return;
  }
  media::mojom::SpeechRecognitionError mojom_error;
  mojom_error.code = MapToMojomError(error);
  mojom_error.details = (error == AsrWebError::kNotAllowed)
                            ? media::mojom::SpeechAudioErrorDetails::kNoMic
                            : media::mojom::SpeechAudioErrorDetails::kNone;
  delegate_->OnSpeechRecognitionEngineError(mojom_error);
}

}  // namespace content
