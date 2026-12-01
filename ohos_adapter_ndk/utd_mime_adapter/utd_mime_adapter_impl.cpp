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

#include "utd_mime_adapter_impl.h"

#include <database/udmf/utd.h>

#include <cstring>
#include <string>

namespace OHOS::NWeb {
namespace {

// UTD filenameExtensions may include a leading dot (e.g. ".xlsm"); MIME
// layer expects extensions without a leading dot.
std::string_view StripLeadingDots(std::string_view ext) {
  while (!ext.empty() && ext.front() == '.') {
    ext.remove_prefix(1);
  }
  return ext;
}

}  // namespace

UtdMimeAdapterImpl& UtdMimeAdapterImpl::GetInstance() {
  static UtdMimeAdapterImpl instance;
  return instance;
}

bool UtdMimeAdapterImpl::GetMimeTypeFromExtension(std::string_view extension,
                                                  std::string* result) {
  base::AutoLock lock(lock_);
  if (extension.empty()) {
    return false;
  }
  std::string ext_with_dot(extension);
  if (ext_with_dot.front() != '.') {
    ext_with_dot = "." + ext_with_dot;
  }

  unsigned int type_count = 0;
  const char** type_ids =
      OH_Utd_GetTypesByFilenameExtension(ext_with_dot.c_str(), &type_count);
  if (type_ids == nullptr || type_count == 0) {
    if (type_ids != nullptr) {
      OH_Utd_DestroyStringList(type_ids, type_count);
    }
    return false;
  }

  bool found = false;
  for (unsigned int i = 0; i < type_count && !found; ++i) {
    OH_Utd* utd = OH_Utd_Create(type_ids[i]);
    if (utd == nullptr) {
      continue;
    }
    unsigned int mime_count = 0;
    const char** mimes = OH_Utd_GetMimeTypes(utd, &mime_count);
    if (mimes != nullptr && mime_count > 0 && mimes[0] != nullptr &&
        mimes[0][0] != '\0') {
      *result = mimes[0];
      found = true;
    }
    OH_Utd_Destroy(utd);
  }
  OH_Utd_DestroyStringList(type_ids, type_count);
  return found;
}

bool UtdMimeAdapterImpl::GetPreferredExtensionForMimeType(
    std::string_view mime_type,
    base::FilePath::StringType* ext) {
  // There is no preferred extension for "application/octet-stream".
  if (mime_type == "application/octet-stream") {
    return false;
  }

  base::AutoLock lock(lock_);
  std::string mime_str(mime_type);

  unsigned int type_count = 0;
  const char** type_ids =
      OH_Utd_GetTypesByMimeType(mime_str.c_str(), &type_count);
  if (type_ids == nullptr || type_count == 0) {
    if (type_ids != nullptr) {
      OH_Utd_DestroyStringList(type_ids, type_count);
    }
    return false;
  }

  bool found = false;
  for (unsigned int i = 0; i < type_count && !found; ++i) {
    OH_Utd* utd = OH_Utd_Create(type_ids[i]);
    if (utd == nullptr) {
      continue;
    }
    unsigned int ext_count = 0;
    const char** exts = OH_Utd_GetFilenameExtensions(utd, &ext_count);
    if (exts != nullptr && ext_count > 0 && exts[0] != nullptr) {
      *ext = std::string(StripLeadingDots(exts[0]));
      found = true;
    }
    OH_Utd_Destroy(utd);
  }

  OH_Utd_DestroyStringList(type_ids, type_count);
  return found;
}

bool UtdMimeAdapterImpl::GetExtensionsForMimeType(
    std::string_view mime_type,
    std::unordered_set<base::FilePath::StringType>* extensions) {
  base::AutoLock lock(lock_);
  unsigned int type_count = 0;
  const char** type_ids =
      OH_Utd_GetTypesByMimeType(std::string(mime_type).c_str(), &type_count);
  if (type_ids == nullptr || type_count == 0) {
    if (type_ids != nullptr) {
      OH_Utd_DestroyStringList(type_ids, type_count);
    }
    return false;
  }

  bool found_any = false;
  for (unsigned int i = 0; i < type_count; ++i) {
    OH_Utd* utd = OH_Utd_Create(type_ids[i]);
    if (utd == nullptr) {
      continue;
    }
    unsigned int ext_count = 0;
    const char** exts = OH_Utd_GetFilenameExtensions(utd, &ext_count);
    if (exts != nullptr && ext_count > 0) {
      for (unsigned int j = 0; j < ext_count; ++j) {
        if (exts[j] != nullptr) {
          extensions->insert(std::string(StripLeadingDots(exts[j])));
          found_any = true;
        }
      }
    }
    OH_Utd_Destroy(utd);
  }

  OH_Utd_DestroyStringList(type_ids, type_count);
  return found_any;
}

}  // namespace OHOS::NWeb
