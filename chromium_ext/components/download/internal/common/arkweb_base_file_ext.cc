/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#ifdef UNSAFE_BUFFERS_BUILD
// TODO(crbug.com/40285824): Remove this and convert code to safer constructs.
#pragma allow_unsafe_buffers
#endif

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <memory>
#include <utility>

#include "arkweb/chromium_ext/url/ohos/log_utils.h"
#include "base/containers/heap_array.h"
#include "base/feature_list.h"
#include "base/files/file.h"
#include "base/files/file_util.h"
#include "base/format_macros.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/metrics/histogram_functions.h"
#include "base/numerics/safe_conversions.h"
#include "base/pickle.h"
#include "base/posix/eintr_wrapper.h"
#include "base/strings/stringprintf.h"
#include "base/threading/thread_restrictions.h"
#include "base/trace_event/trace_event.h"
#include "build/build_config.h"
#include "components/download/public/common/base_file.h"
#include "components/download/public/common/download_interrupt_reasons_utils.h"
#include "components/download/public/common/download_item.h"
#include "components/download/public/common/download_stats.h"
#include "components/services/quarantine/quarantine.h"
#include "crypto/secure_hash.h"

// SEEK_DATA/SEEK_HOLE are not declared by the musl headers used in the OHOS
// toolchain; the values are part of the stable Linux ABI.
#ifndef SEEK_DATA
#define SEEK_DATA 3
#endif
#ifndef SEEK_HOLE
#define SEEK_HOLE 4
#endif

#if BUILDFLAG(ARKWEB_EXT_DOWNLOAD)
#include "third_party/bounds_checking_function/include/securec.h"
#endif

namespace download {

ArkWebBaseFileExt::ArkWebBaseFileExt(uint32_t download_id)
    : BaseFile(download_id) {}

#if BUILDFLAG(ARKWEB_EXT_DOWNLOAD)
BASE_FEATURE(kEnableSparseFileMoveOhosFeature,
             "EnableSparseFileMoveOhosFeature",
             base::FEATURE_ENABLED_BY_DEFAULT);

bool ArkWebBaseFileExt::ReadDataFromFile(int64_t offset,
                                         char* data,
                                         size_t data_len,
                                         const base::FilePath& file_path) {
  LOG(DEBUG) << "BaseFile::ReadDataFromFile file_path: "
             << url::LogUtils::ConvertPathWithMask(file_path.value());

  bool re_open_flag = false;
  if (!file_.IsValid()) {
    LOG(INFO) << "BaseFile::ReadDataFromFile file not valid";
    InitializeFile(&file_, file_path);
    if (!file_.IsValid()) {
      LOG(INFO) << "BaseFile::ReadDataFromFile file initialize fail";
      return false;
    } else {
      re_open_flag = true;
    }
  }

  // Only validate the first chunk of the file. So |offset| cannot be
  // larger than bytes received.
  if (offset > bytes_so_far_) {
    LOG(ERROR) << "BaseFile::ReadDataFromFile offset:" << offset
               << ", bytes_so_far_:" << bytes_so_far_;
    if (re_open_flag) {
      file_.Close();
    }
    return false;
  }

  if (data_len <= 0) {
    if (re_open_flag) {
      file_.Close();
    }
    return true;
  }

  file_.Flush();

  std::unique_ptr<char[]> buffer(new char[data_len]);
  int bytes_read = file_.Read(offset, buffer.get(), data_len);

  if (bytes_read < 0 || static_cast<size_t>(bytes_read) < data_len) {
    LOG(ERROR) << "BaseFile::ReadDataFromFile bytes_read: " << bytes_read
               << ", data_len: " << data_len;
    if (re_open_flag) {
      file_.Close();
    }
    return false;
  }

  if (memcpy_s(data, data_len, buffer.get(), data_len) != EOK) {
    LOG(INFO) << "BaseFile::ReadDataFromFile memcpy fail";
    if (re_open_flag) {
      file_.Close();
    }
    return false;
  }

  if (re_open_flag) {
    file_.Close();
  }
  return true;
}

base::FilePath ArkWebBaseFileExt::GetSaveDirectory(
    const base::FilePath& default_directory) {
  base::FilePath save_directory;
  if (default_directory.empty()) {
    base::GetTempDir(&save_directory);
    save_directory = save_directory.AppendASCII("Download");
    if (!base::DirectoryExists(save_directory)) {
      base::CreateDirectory(save_directory);
    }
  } else {
    save_directory = default_directory;
  }
  return save_directory;
}

// static
bool ArkWebBaseFileExt::SparseQueriesSupported(const base::File& file,
                                               int64_t size) {
  // Only a successful probe or ENXIO (entire file is a hole) proves sparse
  // queries work. Any other error is treated conservatively as unsupported
  // so the caller falls back to the original full copy.
  if (HANDLE_EINTR(lseek(file.GetPlatformFile(), 0, SEEK_DATA)) < 0) {
    return errno == ENXIO;
  }
  // A file that is one single data segment gains nothing from the sparse
  // copy; hand it back to the original copy path.
  int64_t first_hole =
      HANDLE_EINTR(lseek(file.GetPlatformFile(), 0, SEEK_HOLE));
  return first_hole >= 0 && first_hole < size;
}

// static
bool ArkWebBaseFileExt::CopyRange(base::File& src,
                                  base::File& dst,
                                  int64_t offset,
                                  int64_t length) {
  constexpr size_t kBufferSize = 64 * 1024;
  auto buffer = std::make_unique<char[]>(kBufferSize);
  int64_t pos = offset;
  while (length > 0) {
    int read_bytes =
        src.Read(pos, buffer.get(),
                 static_cast<int>(std::min<int64_t>(kBufferSize, length)));
    if (read_bytes <= 0) {
      return false;
    }
    int written = 0;
    while (written < read_bytes) {
      int bytes = dst.Write(pos + written, buffer.get() + written,
                            read_bytes - written);
      if (bytes <= 0) {
        return false;
      }
      written += bytes;
    }
    pos += read_bytes;
    length -= read_bytes;
  }
  return true;
}

// static
bool ArkWebBaseFileExt::CopyDataSegments(base::File& src,
                                         base::File& dst,
                                         int64_t size,
                                         int64_t* copied_bytes,
                                         int64_t* segments) {
  int64_t pos = 0;
  while (pos < size) {
    int64_t data = HANDLE_EINTR(lseek(src.GetPlatformFile(), pos, SEEK_DATA));
    if (data < 0) {
      if (errno != ENXIO) {
        return false;
      }
      // No data past |pos|; the trailing hole is covered by the
      // SetLength()/Flush() below, which must still run to give the
      // destination the full source size.
      break;
    }
    if (data >= size) {
      break;
    }
    int64_t hole = HANDLE_EINTR(lseek(src.GetPlatformFile(), data, SEEK_HOLE));
    if (hole < 0 || hole <= data) {
      // A hole cannot start at or before a data offset; treat it as a
      // filesystem anomaly and fall back to the full copy.
      return false;
    }
    if (!CopyRange(src, dst, data, std::min(hole, size) - data)) {
      return false;
    }
    *copied_bytes += std::min(hole, size) - data;
    *segments += 1;
    pos = hole;
  }
  // SetLength() wraps ftruncate and Flush() wraps fsync; both retry on EINTR.
  return dst.SetLength(size) && dst.Flush();
}

// static
ArkWebBaseFileExt::SparseMoveResult ArkWebBaseFileExt::MoveFileSparse(
    const base::FilePath& from,
    const base::FilePath& to) {
  // Preserve the source permission bits for the destination restore below.
  // base::File::Info does not carry mode bits, so use the posix helpers.
  int mode_bits = 0;
  if (!base::GetPosixFilePermissions(from, &mode_bits)) {
    return SparseMoveResult::kFallback;
  }

  base::File src(from, base::File::FLAG_OPEN | base::File::FLAG_READ);
  if (!src.IsValid() || !SparseQueriesSupported(src, src.GetLength())) {
    return SparseMoveResult::kFallback;
  }

  base::File::Info info;
  if (!src.GetInfo(&info) || info.is_directory) {
    return SparseMoveResult::kFallback;
  }

  int64_t copied_bytes = 0;
  int64_t segments = 0;
  TRACE_EVENT_BEGIN2("download", "DownloadFileMoveSparse", "size", info.size,
                     "from", url::LogUtils::ConvertPathWithMask(from.value()));

  // FLAG_CREATE_ALWAYS truncates any pre-existing destination, matching the
  // O_WRONLY|O_CREAT|O_TRUNC of the original implementation.
  base::File dst(to, base::File::FLAG_CREATE_ALWAYS | base::File::FLAG_WRITE);
  if (!dst.IsValid()) {
    TRACE_EVENT_END0("download", "DownloadFileMoveSparse");
    return SparseMoveResult::kFallback;
  }

  if (!CopyDataSegments(src, dst, info.size, &copied_bytes, &segments)) {
    // Keep the partial destination to match the original cross-volume copy
    // failure behavior; the full-copy fallback reopens it with
    // FLAG_CREATE_ALWAYS (O_TRUNC).
    dst.Close();
    TRACE_EVENT_END0("download", "DownloadFileMoveSparse");
    return SparseMoveResult::kFailed;
  }
  dst.Close();

  // The File constructor applied the umask; restore the source permissions.
  base::SetPosixFilePermissions(to, mode_bits);

  // The destination is complete and on disk; remove the source. A failure
  // here leaves a stale cache file behind but the move itself succeeded.
  if (!base::DeleteFile(from)) {
    LOG(ERROR) << "BaseFile::MoveFileSparse unlink source failed";
  }
  TRACE_EVENT_END2("download", "DownloadFileMoveSparse", "copied_bytes",
                   copied_bytes, "segments", segments);
  return SparseMoveResult::kSucceeded;
}

DownloadInterruptReason ArkWebBaseFileExt::MoveWithRenameProbe(
    const base::FilePath& from,
    const base::FilePath& to) {
  // rename() fails with EXDEV based on the mount topology, not st_dev;
  // probing it directly is exact and keeps the same-mount case atomic.
  if (HANDLE_EINTR(rename(from.value().c_str(), to.value().c_str())) == 0) {
    // Same mount: atomic rename, zero copy.
    return DOWNLOAD_INTERRUPT_REASON_NONE;
  }
  if (errno != EXDEV) {
    // Other rename errors (read-only, permissions) go through the
    // original path for accurate error mapping.
    return MoveFileAndAdjustPermissions(to);
  }
  SparseMoveResult move_result = MoveFileSparse(from, to);
  if (move_result == SparseMoveResult::kFallback) {
    // Sparse copy unsupported at the probe/open stage; fall back to the
    // original full move.
    return MoveFileAndAdjustPermissions(to);
  }
  if (move_result == SparseMoveResult::kFailed) {
    // The segment copy failed mid-way. Retrying with a full copy would
    // discard the copied bytes and repeat the write only to fail again.
    // Report FILE_FAILED instead: the download is interrupted and a later
    // manual resume re-opens the target with O_TRUNC and re-runs the sparse
    // copy, so no bytes are copied twice.
    return DOWNLOAD_INTERRUPT_REASON_FILE_FAILED;
  }
  return DOWNLOAD_INTERRUPT_REASON_NONE;
}

DownloadInterruptReason ArkWebBaseFileExt::RenameSparseAware(
    const base::FilePath& new_path) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  // Kill switch for the sparse-aware cross-volume move: with the feature
  // disabled the original BaseFile::Rename path is fully restored. Dense
  // (hole-free) files are handed back to the original copy path by
  // SparseQueriesSupported, so only genuinely sparse files take the
  // segment-copy route.
  if (!base::FeatureList::IsEnabled(kEnableSparseFileMoveOhosFeature)) {
    return BaseFile::Rename(new_path);
  }
  if (new_path == full_path_) {
    return BaseFile::Rename(new_path);
  }

  if (download_id_ != DownloadItem::kInvalidId) {
    TRACE_EVENT_BEGIN2("download", "DownloadFileRename", "old_filename",
                       url::LogUtils::ConvertPathWithMask(full_path_.value()),
                       "new_filename",
                       url::LogUtils::ConvertPathWithMask(new_path.value()));
  }

  bool was_in_progress = in_progress();
  Close();

  // Mirrors BaseFile::Rename() / MoveFileAndAdjustPermissions(): make sure
  // the target directory exists and the destination file exists so its
  // original permissions can be restored after the move.
  base::CreateDirectory(new_path.DirName());
  struct stat st = {};
  DownloadInterruptReason result = DOWNLOAD_INTERRUPT_REASON_NONE;
  if (!base::PathExists(new_path) && !base::WriteFile(new_path, "")) {
    result = LogSystemError("WriteFile", errno);
  }
  bool stat_succeeded = result == DOWNLOAD_INTERRUPT_REASON_NONE &&
                        stat(new_path.value().c_str(), &st) == 0;
  if (result == DOWNLOAD_INTERRUPT_REASON_NONE && !stat_succeeded) {
    LogSystemError("stat", errno);
  }

  if (result == DOWNLOAD_INTERRUPT_REASON_NONE) {
    result = MoveWithRenameProbe(full_path_, new_path);
  }
  if (result == DOWNLOAD_INTERRUPT_REASON_NONE) {
    if (stat_succeeded) {
      if (chmod(new_path.value().c_str(), st.st_mode) < 0) {
        LogSystemError("chmod", errno);
      }
    }
    full_path_ = new_path;
  }

  // Re-open the file if it was still receiving data, mirroring
  // BaseFile::Rename().
  DownloadInterruptReason open_result = DOWNLOAD_INTERRUPT_REASON_NONE;
  if (was_in_progress) {
    int64_t bytes_wasted = 0;
    open_result = Open(std::string(), &bytes_wasted);
  }
  if (download_id_ != DownloadItem::kInvalidId) {
    TRACE_EVENT_END0("download", "DownloadFileRename");
  }
  return result == DOWNLOAD_INTERRUPT_REASON_NONE ? open_result : result;
}
#endif

}  // namespace download
