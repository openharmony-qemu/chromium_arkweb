// Copyright (c) 2025 Huawei Device Co., Ltd. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef MEDIA_AUDIO_OHOS_OHOS_AUDIO_CAPTURER_CALLBACK_H_
#define MEDIA_AUDIO_OHOS_OHOS_AUDIO_CAPTURER_CALLBACK_H_

#include "arkweb/ohos_adapter_ndk/interfaces/audio_capturer_adapter.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/single_thread_task_runner.h"

namespace media {
using namespace OHOS::NWeb;

class OHOSAudioCapturerSource;

// Client callback of the OHOS audio capturer, mirroring
// OHOSAudioOutputCallback: one instance is owned by OHOSAudioCapturerSource and
// every callback arrives on a platform audio thread. Data reads are forwarded
// to the source directly, interrupts (which may stop the stream for good, e.g.
// when the screen is turned off) are posted to the thread owning the source.
class OHOSAudioCapturerCallback : public AudioCapturerReadCallbackAdapter {
 public:
  OHOSAudioCapturerCallback(
      base::WeakPtr<OHOSAudioCapturerSource> source,
      scoped_refptr<base::SingleThreadTaskRunner> main_task_runner);

  ~OHOSAudioCapturerCallback() override;

  // AudioCapturerReadCallbackAdapter implementation.
  void OnReadData(size_t length) override;

  // Invoked when the platform interrupts the audio capturer, e.g. the screen is
  // turned off and the capture stream is forcibly stopped.
  void OnInterruptEvent(AudioCapturerInterruptHint hint) override;

 private:
  base::WeakPtr<OHOSAudioCapturerSource> source_;
  scoped_refptr<base::SingleThreadTaskRunner> main_task_runner_;
};

}  // namespace media

#endif  // MEDIA_AUDIO_OHOS_OHOS_AUDIO_CAPTURER_CALLBACK_H_
