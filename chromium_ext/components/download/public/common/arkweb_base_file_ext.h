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

#ifndef COMPONENTS_ARKWEB_DOWNLOAD_PUBLIC_COMMON_BASE_FILE_EXT_H_
#define COMPONENTS_ARKWEB_DOWNLOAD_PUBLIC_COMMON_BASE_FILE_EXT_H_

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <string>

#if BUILDFLAG(IS_ARKWEB_EXT)
#include "arkweb/ohos_nweb_ex/build/features/features.h"
#endif
#include "base/check.h"
#include "base/files/file.h"
#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/functional/callback_forward.h"
#include "base/gtest_prod_util.h"
#include "base/memory/weak_ptr.h"
#include "base/sequence_checker.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "components/download/public/common/download_export.h"
#include "components/download/public/common/download_interrupt_reasons.h"
#include "components/services/quarantine/public/mojom/quarantine.mojom.h"
#include "crypto/secure_hash.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/base/net_errors.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace download {

// File being downloaded and saved to disk. This is a base class
// for DownloadFile and SaveFile, which keep more state information. BaseFile
// considers itself the owner of the physical file and will delete it when the
// BaseFile object is destroyed unless the ownership is revoked via a call to
// Detach().
class COMPONENTS_DOWNLOAD_EXPORT ArkWebBaseFileExt : public BaseFile {
 public:
  // May be constructed on any thread.  All other routines (including
  // destruction) must occur on the same sequence.
  explicit ArkWebBaseFileExt(uint32_t download_id);

  ArkWebBaseFileExt(const ArkWebBaseFileExt&) = delete;
  ArkWebBaseFileExt& operator=(const ArkWebBaseFileExt&) = delete;

  ~ArkWebBaseFileExt() = default;

  ArkWebBaseFileExt* AsArkWebBaseFileExt() override { return this; }

#if BUILDFLAG(ARKWEB_EXT_DOWNLOAD)
  bool ReadDataFromFile(int64_t offset,
                        char* data,
                        size_t data_len,
                        const base::FilePath& file_path);
  base::FilePath GetSaveDirectory(const base::FilePath& default_directory);

  // Renames the file to |new_path|. Parallel downloads
  // leave a sparse intermediate file (slices writing at far-apart offsets);
  // a cross-volume move would materialize the holes as tens of seconds of
  // zero-page copying, so only the real data segments are copied and the
  // destination is ftruncate()d to the full size. Same-volume renames and
  // sparse-copy failures keep the original BaseFile::Rename() behavior.
  DownloadInterruptReason RenameSparseAware(const base::FilePath& new_path);

 private:
  enum class SparseMoveResult {
    kSucceeded,
    // The sparse path cannot run (probe/open stage); the full-copy fallback
    // is safe because nothing has been written to the destination yet.
    kFallback,
    // The copy failed after data was already written. The caller reports
    // FILE_FAILED: the download is interrupted and a manual resume
    // re-opens the target with O_TRUNC and re-runs the sparse copy.
    kFailed,
  };

  // Returns true if the sparse segment copy is worth taking for |file|:
  // the filesystem must support SEEK_HOLE/SEEK_DATA queries and the file
  // must actually contain at least one hole. Dense files gain nothing from
  // the sparse path and fall back to the original copy.
  static bool SparseQueriesSupported(const base::File& file, int64_t size);

  // Copies [offset, offset + length) from |src| to |dst| in 64KB chunks.
  // Returns false on the first IO error.
  static bool CopyRange(base::File& src,
                        base::File& dst,
                        int64_t offset,
                        int64_t length);

  // Copies only the real data segments of the |size|-byte file on |src|
  // (skipping holes via SEEK_DATA/SEEK_HOLE), then ftruncate()s |dst| to
  // |size| and fsync()s it. On success reports the copied byte count and
  // segment count through |copied_bytes| / |segments|. Returns false on
  // any failure.
  static bool CopyDataSegments(base::File& src,
                               base::File& dst,
                               int64_t size,
                               int64_t* copied_bytes,
                               int64_t* segments);

  // Sparse-aware copy using SEEK_HOLE/SEEK_DATA. kFallback is returned when
  // the probe/open stage fails (nothing written yet); kFailed when the
  // segment copy fails mid-way. The caller only falls back to the full move
  // path for kFallback.
  static SparseMoveResult MoveFileSparse(const base::FilePath& from,
                                         const base::FilePath& to);

  // Moves |from| to |to|, probing rename() first: same-mount renames stay
  // atomic, EXDEV takes the sparse segment copy for sparse files, and any
  // other error goes through the original move for accurate error mapping.
  DownloadInterruptReason MoveWithRenameProbe(const base::FilePath& from,
                                              const base::FilePath& to);
#endif
};

}  // namespace download

#endif  // COMPONENTS_ARKWEB_DOWNLOAD_PUBLIC_COMMON_BASE_FILE_EXT_H_
