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

#ifndef ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_SPEECH_OHOS_SPEECH_LISTENER_PROXY_H_
#define ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_SPEECH_OHOS_SPEECH_LISTENER_PROXY_H_

#include <memory>
#include <string>
#include <utility>

#include "arkweb/chromium_ext/content/browser/speech/ohos_speech_recognition_engine.h"
#include "arkweb/ohos_adapter_ndk/arkts_adapter/arkts_speech_recognizer_adapter.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/logging.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"

namespace content {

// AsrListener implementation handed to ArktsSpeechRecognizerAdapter.
// The adapter invokes listeners on the Ark-runtime worker thread, but
// OhosSpeechRecognitionEngine lives on the IO thread and can be destroyed at
// any moment (e.g. abort() while the kit is still delivering onResult). Calling
// the engine directly through a raw pointer therefore races with its
// destruction, which corrupted the heap and crashed in the field.
// This proxy decouples the two: the adapter owns it by std::shared_ptr (so it
// stays alive for the duration of an in-flight call), and every callback just
// posts a task to the engine's runner carrying its WeakPtr. Once the engine is
// gone the posted task is dropped, and the proxy itself is a no-op object. This
// is the same pattern as OHOSScreenCaptureCallback in
// chromium_ext/third_party/webrtc/modules/desktop_capture/ohos/ and mirrors
// what OhosSpeechRecognitionEngine already does for its own delegate.
// Threading: all methods only touch |io_runner_| and copy |engine_|; the
// WeakPtr is never dereferenced here, only on the IO thread inside the posted task.
class OhosSpeechListenerProxy : public AsrListener {
 public:
  OhosSpeechListenerProxy(scoped_refptr<base::SequencedTaskRunner> io_runner,
                          base::WeakPtr<OhosSpeechRecognitionEngine> engine)
      : io_runner_(std::move(io_runner)), engine_(std::move(engine)) {
    DCHECK(io_runner_);
  }

  OhosSpeechListenerProxy(const OhosSpeechListenerProxy&) = delete;
  OhosSpeechListenerProxy& operator=(const OhosSpeechListenerProxy&) = delete;

  ~OhosSpeechListenerProxy() override = default;

  void OnStart(const std::string& session_id) override {
    io_runner_->PostTask(
        FROM_HERE, base::BindOnce(&OhosSpeechRecognitionEngine::HandleStartOnIO,
                                  engine_, session_id));
  }

  void OnEvent(const std::string& session_id, int event_code) override {
    io_runner_->PostTask(
        FROM_HERE, base::BindOnce(&OhosSpeechRecognitionEngine::HandleEventOnIO,
                                  engine_, session_id, event_code));
  }

  void OnResult(const std::string& session_id,
                const AsrRecognitionResult& result) override {
    io_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(&OhosSpeechRecognitionEngine::HandleResultOnIO, engine_,
                       result.isFinal, result.text));
  }

  void OnComplete(const std::string& session_id) override {
    io_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(&OhosSpeechRecognitionEngine::HandleCompleteOnIO,
                       engine_));
  }

  void OnError(const std::string& session_id, AsrWebError error) override {
    io_runner_->PostTask(
        FROM_HERE, base::BindOnce(&OhosSpeechRecognitionEngine::HandleErrorOnIO,
                                  engine_, error));
  }

 private:
  scoped_refptr<base::SequencedTaskRunner> io_runner_;
  base::WeakPtr<OhosSpeechRecognitionEngine> engine_;
};

}  // namespace content

#endif  // ARKWEB_CHROMIUM_EXT_CONTENT_BROWSER_SPEECH_OHOS_SPEECH_LISTENER_PROXY_H_
