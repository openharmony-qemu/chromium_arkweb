// Copyright (c) 2025 Huawei Device Co., Ltd. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ohos_audio_capturer_callback.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/logging.h"
#include "ohos_audio_capturer_source.h"

namespace media {

OHOSAudioCapturerCallback::OHOSAudioCapturerCallback(
    base::WeakPtr<OHOSAudioCapturerSource> source,
    scoped_refptr<base::SingleThreadTaskRunner> main_task_runner)
    : source_(source), main_task_runner_(std::move(main_task_runner)) {}

OHOSAudioCapturerCallback::~OHOSAudioCapturerCallback() = default;

void OHOSAudioCapturerCallback::OnReadData(size_t length) {
  if (source_) {
    source_->ReadData();
  }
}

void OHOSAudioCapturerCallback::OnInterruptEvent(
    AudioCapturerInterruptHint hint) {
  // Runs on a platform audio callback thread: never touch the source here,
  // report the failure on the thread owning the source instead.
  if (hint != AudioCapturerInterruptHint::INTERRUPT_HINT_STOP) {
    LOG(WARNING) << "OHOSAudioCapturerCallback interrupt ignored, hint:"
                 << static_cast<int>(hint);
    return;
  }
  LOG(INFO) << "OHOSAudioCapturerCallback capturer stopped by system";
  if (!source_ || !main_task_runner_) {
    return;
  }
  main_task_runner_->PostTask(
      FROM_HERE, base::BindOnce(&OHOSAudioCapturerSource::NotifyCaptureError,
                                source_, "Audio capturer stopped by system"));
}

}  // namespace media
