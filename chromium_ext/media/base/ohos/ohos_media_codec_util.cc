// Copyright (c) 2024 Huawei Device Co., Ltd. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ohos_media_codec_util.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "base/logging.h"

namespace media {
// static
CapabilityData OHOSMediaCodecUtil::GetCodecCapability(const std::string& mime,
                                                      bool isCodec) {
  std::shared_ptr<CapabilityDataAdapter> data =
      OhosAdapterHelper::GetInstance()
          .GetMediaCodecListAdapter()
          .GetCodecCapability(mime, isCodec);

  CapabilityData result;

  if (!data) {
    return result;
  }

  result.maxWidth = data->GetMaxWidth();
  result.maxHeight = data->GetMaxHeight();
  result.maxframeRate = data->GetMaxframeRate();
  return result;
}

namespace {
const char kMp3MimeType[] = "audio/mpeg";
const char kAacMimeType[] = "audio/mp4a-latm";
const char kOpusMimeType[] = "audio/opus";
const char kVorbisMimeType[] = "audio/vorbis";
const char kFLACMimeType[] = "audio/flac";
const char kAc3MimeType[] = "audio/ac3";
const char kEac3MimeType[] = "audio/eac3";
const char kBitstreamAudioMimeType[] = "audio/raw";
const char kAvcMimeType[] = "video/avc";
const char kDolbyVisionMimeType[] = "video/dolby-vision";
const char kHevcMimeType[] = "video/hevc";
const char kVp8MimeType[] = "video/x-vnd.on2.vp8";
const char kVp9MimeType[] = "video/x-vnd.on2.vp9";
const char kAv1MimeType[] = "video/av01";
const char kDtsMimeType[] = "audio/vnd.dts";
const char kDtseMimeType[] = "audio/vnd.dts;profile=lbr";
const char kDtsxP2MimeType[] = "audio/vnd.dts.uhd;profile=p2";

// Raw profile values reported by OH_AVCapability_GetSupportedProfiles. They
// mirror OH_AVCProfile/OH_HEVCProfile/OH_VP9Profile/OH_AV1Profile; duplicated
// here because this target does not depend on the multimedia sysroot headers.
constexpr int32_t kAvcProfileBaseline = 0;
constexpr int32_t kAvcProfileHigh = 4;
constexpr int32_t kAvcProfileMain = 8;
constexpr int32_t kAvcProfileHigh10 = 110;
constexpr int32_t kAvcProfileHigh422 = 122;
constexpr int32_t kAvcProfileHigh444 = 244;

constexpr int32_t kHevcProfileMain = 0;
constexpr int32_t kHevcProfileMain10 = 1;
constexpr int32_t kHevcProfileMainStill = 2;

constexpr int32_t kAv1ProfileMain = 0;
constexpr int32_t kAv1ProfileProfessional = 2;

std::vector<VideoCodecProfile> ConvertOhosProfilesToVideoCodecProfiles(
    VideoCodec codec,
    const std::vector<int32_t>& ohos_profiles) {
  std::vector<VideoCodecProfile> profiles;
  for (int32_t profile : ohos_profiles) {
    switch (codec) {
      case VideoCodec::kH264:
        switch (profile) {
          case kAvcProfileBaseline:
            profiles.push_back(H264PROFILE_BASELINE);
            break;
          case kAvcProfileMain:
            profiles.push_back(H264PROFILE_MAIN);
            break;
          case kAvcProfileHigh:
            profiles.push_back(H264PROFILE_HIGH);
            break;
          case kAvcProfileHigh10:
            profiles.push_back(H264PROFILE_HIGH10PROFILE);
            break;
          case kAvcProfileHigh422:
            profiles.push_back(H264PROFILE_HIGH422PROFILE);
            break;
          case kAvcProfileHigh444:
            profiles.push_back(H264PROFILE_HIGH444PREDICTIVEPROFILE);
            break;
          default:
            break;
        }
        break;
      case VideoCodec::kHEVC:
        switch (profile) {
          case kHevcProfileMain:
            profiles.push_back(HEVCPROFILE_MAIN);
            break;
          case kHevcProfileMain10:
            profiles.push_back(HEVCPROFILE_MAIN10);
            break;
          case kHevcProfileMainStill:
            profiles.push_back(HEVCPROFILE_MAIN_STILL_PICTURE);
            break;
          default:
            break;
        }
        break;
      case VideoCodec::kAV1:
        if (profile >= kAv1ProfileMain && profile <= kAv1ProfileProfessional) {
          profiles.push_back(static_cast<VideoCodecProfile>(
              AV1PROFILE_PROFILE_MAIN + profile));
        }
        break;
      default:
        break;
    }
  }
  return profiles;
}
}  // namespace

// static
VideoCodecCapabilityData OHOSMediaCodecUtil::GetVideoCodecCapability(
    VideoCodec codec,
    bool is_encoder) {
  VideoCodecCapabilityData result;
  std::string mime = CodecToOHOSMimeType(codec);
  if (mime.empty()) {
    return result;
  }

  std::shared_ptr<CapabilityDataAdapter> data =
      OhosAdapterHelper::GetInstance()
          .GetMediaCodecListAdapter()
          .GetCodecCapability(mime, is_encoder);
  if (!data) {
    return result;
  }

  result.maxWidth = data->GetMaxWidth();
  result.maxHeight = data->GetMaxHeight();
  std::vector<int32_t> raw_profiles = data->GetSupportedProfiles();
  LOG(INFO) << "[OHOSMediaCodecUtil] codec=" << static_cast<int32_t>(codec)
            << " mime=" << mime << " max=" << result.maxWidth << "x"
            << result.maxHeight << " raw_oh_profiles=" << raw_profiles.size();
  for (int32_t raw_profile : raw_profiles) {
    LOG(INFO) << "[OHOSMediaCodecUtil]   raw_oh_profile=" << raw_profile;
  }
  result.profiles =
      ConvertOhosProfilesToVideoCodecProfiles(codec, raw_profiles);
  for (VideoCodecProfile profile : result.profiles) {
    LOG(INFO) << "[OHOSMediaCodecUtil]   mapped_profile="
              << GetProfileName(profile);
  }
  return result;
}

// static
std::string OHOSMediaCodecUtil::CodecToOHOSMimeType(AudioCodec codec) {
  return CodecToOHOSMimeType(codec, kUnknownSampleFormat);
}

// static
std::string OHOSMediaCodecUtil::CodecToOHOSMimeType(AudioCodec codec,
    SampleFormat sample_format) {
  // Passthrough is possible for some bitstream formats.
  const bool is_passthrough = sample_format == kSampleFormatDts ||
                              sample_format == kSampleFormatDtsxP2 ||
                              sample_format == kSampleFormatAc3 ||
                              sample_format == kSampleFormatEac3 ||
                              sample_format == kSampleFormatMpegHAudio;

  if (IsPassthroughAudioFormat(codec) || is_passthrough) {
    return kBitstreamAudioMimeType;
  }

  switch (codec) {
    case AudioCodec::kMP3:
      return kMp3MimeType;
    case AudioCodec::kVorbis:
      return kVorbisMimeType;
    case AudioCodec::kFLAC:
      return kFLACMimeType;
    case AudioCodec::kOpus:
      return kOpusMimeType;
    case AudioCodec::kAAC:
      return kAacMimeType;
    case AudioCodec::kAC3:
      return kAc3MimeType;
    case AudioCodec::kEAC3:
      return kEac3MimeType;
    case AudioCodec::kDTS:
      return kDtsMimeType;
    case AudioCodec::kDTSE:
      return kDtseMimeType;
    case AudioCodec::kDTSXP2:
      return kDtsxP2MimeType;
    default:
      return std::string();
  }
}

// static
std::string OHOSMediaCodecUtil::CodecToOHOSMimeType(VideoCodec codec) {
  switch (codec) {
    case VideoCodec::kH264:
      return kAvcMimeType;
    case VideoCodec::kHEVC:
      return kHevcMimeType;
    case VideoCodec::kVP8:
      return kVp8MimeType;
    case VideoCodec::kVP9:
      return kVp9MimeType;
    case VideoCodec::kDolbyVision:
      return kDolbyVisionMimeType;
    case VideoCodec::kAV1:
      return kAv1MimeType;
    default:
      return std::string();
  }
}

// static
bool OHOSMediaCodecUtil::IsPassthroughAudioFormat(AudioCodec codec) {
  switch (codec) {
    case AudioCodec::kAC3:
    case AudioCodec::kEAC3:
    case AudioCodec::kDTS:
    case AudioCodec::kDTSXP2:
    case AudioCodec::kMpegHAudio:
      return true;
    default:
      return false;
  }
}

static bool CanDecodeInternal(const std::string& mime, bool is_secure) {
  if (mime.empty()) {
    return false;
  }

  std::shared_ptr<CapabilityDataAdapter> data =
      OhosAdapterHelper::GetInstance()
          .GetMediaCodecListAdapter()
          .GetCodecCapability(mime, false);
  if (!data) {
    return false;
  }
  return true;
}

// static
bool OHOSMediaCodecUtil::CanDecode(VideoCodec codec, bool is_secure) {
  std::string mime = CodecToOHOSMimeType(codec);
  return CanDecodeInternal(mime, is_secure);
}

// static
bool OHOSMediaCodecUtil::CanDecode(AudioCodec codec) {
  std::string mime = CodecToOHOSMimeType(codec);
  return CanDecodeInternal(mime, false);
}
}  // namespace media
