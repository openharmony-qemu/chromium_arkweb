// Copyright (c) 2024 Huawei Device Co., Ltd. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "net/base/platform_mime_util.h"

#include <string>

#include "arkweb/chromium_ext/third_party/xdg_shared_mime_info/mime_cache.h"
#include "base/nix/mime_util_xdg.h"
#include "build/build_config.h"

#if BUILDFLAG(ARKWEB_UTD_MIME_FALLBACK)
#include "arkweb/ohos_adapter_ndk/interfaces/ohos_adapter_helper.h"
#include "arkweb/ohos_adapter_ndk/interfaces/utd_mime_adapter.h"
#include "net/base/mime_util.h"
#endif

namespace net {

#if BUILDFLAG(ARKWEB_UTD_MIME_FALLBACK)
using OHOS::NWeb::UtdMimeAdapter;
namespace {

// Returns the UTD MIME adapter from the global OhosAdapterHelper.
UtdMimeAdapter* GetUtdMimeAdapter() {
  return &OHOS::NWeb::OhosAdapterHelper::GetInstance()
              .GetUtdMimeAdapterInstance();
}

}  // namespace
#endif

bool PlatformMimeUtil::GetPlatformMimeTypeFromExtension(
    const base::FilePath::StringType& ext,
    std::string* result) const {
  return xdg_shared_mime_info::GetMimeCacheTypeFromExtension(ext, result);
}

// MIME type -> extension.
bool PlatformMimeUtil::GetPlatformPreferredExtensionForMimeType(
    std::string_view mime_type,
    base::FilePath::StringType* ext) const {
#if BUILDFLAG(ARKWEB_UTD_MIME_FALLBACK)
  if (UtdMimeAdapter* adapter = GetUtdMimeAdapter()) {
    return adapter->GetPreferredExtensionForMimeType(mime_type, ext);
  }
#endif
  return false;
}

// MIME type -> all extensions.
void PlatformMimeUtil::GetPlatformExtensionsForMimeType(
    std::string_view mime_type,
    std::unordered_set<base::FilePath::StringType>* extensions) const {
#if BUILDFLAG(ARKWEB_UTD_MIME_FALLBACK)
  if (UtdMimeAdapter* adapter = GetUtdMimeAdapter()) {
    adapter->GetExtensionsForMimeType(mime_type, extensions);
  }
#endif
}

#if BUILDFLAG(ARKWEB_UTD_MIME_FALLBACK)
// extension -> MIME type.
bool PlatformMimeUtil::GetUtdMimeTypeFromExtension(
    const base::FilePath::StringType& ext,
    std::string* result) const {
  std::string_view ext_str(ext);
  if (UtdMimeAdapter* adapter = GetUtdMimeAdapter()) {
    return adapter->GetMimeTypeFromExtension(ext_str, result);
  }
  return false;
}
#endif
}  // namespace net
