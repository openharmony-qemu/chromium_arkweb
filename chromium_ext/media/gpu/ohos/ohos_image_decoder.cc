/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#include "media/gpu/ohos/ohos_image_decoder.h"

#include <utility>

#include "base/logging.h"
#include "media/gpu/macros.h"
// #include "ui/gfx/geometry/size.h"  // Used by the old capability profile.

namespace media {

namespace {

// Dimensions advertised by the old capability profile.
// constexpr int kMaxDecodedImageWidth = 7680;
// constexpr int kMaxDecodedImageHeight = 4320;
// constexpr int kMinDecodedImageWidth = 2;
// constexpr int kMinDecodedImageHeight = 2;
// Actual pixel data size per row of RGBA_8888
constexpr int32_t kPixelFormatBytes = 4;
}  // namespace

OhosImageDecoder::OhosImageDecoder() = default;
OhosImageDecoder::~OhosImageDecoder() = default;

bool OhosImageDecoder::Initialize() {
  OhosImageDecoderAdapter_ = OHOS::NWeb::OhosAdapterHelper::GetInstance()
                                 .CreateOhosImageDecoderAdapter();
  return !!OhosImageDecoderAdapter_;
}

OhosImageDecodeStatus OhosImageDecoder::Decode(
    base::span<const uint8_t> encoded_image) {
  if (!OhosImageDecoderAdapter_->Decode(
          encoded_image.data(), encoded_image.size(), GetDecodeAllocatorType(),
          IsYuvFormat())) {
    LOG(ERROR) << "[HeifSupport] Decode image failed.";
    return OhosImageDecodeStatus::kExecuteDecodeFailed;
  }
  LOG(INFO) << "[HeifSupport] Decode native window buffer";
  return OhosImageDecodeStatus::kSuccess;
}

OhosImageDecodeStatus OhosImageDecoder::Decode(const uint8_t* data, uint32_t size) {
  if (!OhosImageDecoderAdapter_->Decode(
          data, size, GetDecodeAllocatorType(),
          IsYuvFormat())) {
    LOG(ERROR) << "[HeifSupport] Decode image failed.";
    return OhosImageDecodeStatus::kExecuteDecodeFailed;
  }
  LOG(INFO) << "[HeifSupport] Decode native window buffer "
            << GetOhosImageDecoderAdapter()->GetNativeWindowBuffer();
  return OhosImageDecodeStatus::kSuccess;
}

std::vector<uint8_t> OhosImageDecoder::GetPixelData() {
  // 1. Calculate the buffer size (using stride instead of width * 4)
  int32_t height = OhosImageDecoderAdapter_->GetImageHeight();
  int32_t width = OhosImageDecoderAdapter_->GetImageWidth();
  base::CheckedNumeric<size_t> checked_size = 
      base::CheckedNumeric<size_t>(width) * height * kPixelFormatBytes;
  if (!checked_size.IsValid()) {
    LOG(ERROR) << "[HeifSupport] Image dimensions too large, overflow detected: "
              << width << "x" << height;
    return {};
  }
  size_t bufferSize = checked_size.ValueOrDie();
  LOG(INFO) << "[HeifSupport] OhosImageDecoder::GetPixelData"
            << " height: " << height
            << " width: " << width
            << " bufferSize: " << bufferSize;

  // 2. Allocate a buffer
  std::vector<uint8_t> pixelBuffer(bufferSize);
  
  // 3. Read pixel data
  bool success = OhosImageDecoderAdapter_->ReadPixels(pixelBuffer.data(), &bufferSize);
  if (!success) {
    LOG(ERROR) << "[HeifSupport] read pixels error";
    return {};
  }
  return pixelBuffer;
}

int32_t OhosImageDecoder::GetImageWidth() const {
  return OhosImageDecoderAdapter_->GetImageWidth();
}

int32_t OhosImageDecoder::GetImageHeight() const {
  return OhosImageDecoderAdapter_->GetImageHeight();
}

// Retained for review with the disabled image decode worker.
// gpu::ImageDecodeAcceleratorSupportedProfile
// OhosImageDecoder::GetSupportedProfile() const {
//   gpu::ImageDecodeAcceleratorSupportedProfile profile;
//   profile.image_type = GetType();
//   profile.min_encoded_dimensions =
//       gfx::Size(kMinDecodedImageWidth, kMinDecodedImageHeight);
//   profile.max_encoded_dimensions =
//       gfx::Size(kMaxDecodedImageWidth, kMaxDecodedImageHeight);
//   DCHECK_NE(gpu::ImageDecodeAcceleratorType::kUnknown, profile.image_type);
//
//   profile.subsamplings.push_back(gpu::ImageDecodeAcceleratorSubsampling::k420);
//   return profile;
// }

std::unique_ptr<media::NativePixmapAndSizeInfo>
OhosImageDecoder::ExportAsNativePixmapDmaBuf(OhosImageDecodeStatus* status) {
  return nullptr;
}

OHOS::NWeb::OhosImageDecoderAdapter*
OhosImageDecoder::GetOhosImageDecoderAdapter() {
  return OhosImageDecoderAdapter_.get();
}

void OhosImageDecoder::ReleaseDecodedPixelMap() {
  if (OhosImageDecoderAdapter_) {
    LOG(INFO) << "[HeifSupport] ReleaseDecodedPixelMap native window buffer";
    OhosImageDecoderAdapter_->ReleasePixelMap();
  }
}

}  // namespace media
