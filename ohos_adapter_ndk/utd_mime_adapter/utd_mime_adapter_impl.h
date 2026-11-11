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

#ifndef UTD_MIME_ADAPTER_IMPL_H
#define UTD_MIME_ADAPTER_IMPL_H

#include "base/synchronization/lock.h"
#include "arkweb/ohos_adapter_ndk/interfaces/utd_mime_adapter.h"

namespace OHOS::NWeb {

class UtdMimeAdapterImpl : public UtdMimeAdapter {
 public:
  static UtdMimeAdapterImpl& GetInstance();

  ~UtdMimeAdapterImpl() override = default;

  bool GetMimeTypeFromExtension(std::string_view extension,
                                std::string* result) override;

  bool GetPreferredExtensionForMimeType(
      std::string_view mime_type,
      base::FilePath::StringType* ext) override;

  bool GetExtensionsForMimeType(
      std::string_view mime_type,
      std::unordered_set<base::FilePath::StringType>* extensions) override;

 private:
  // Guards all OH_Utd_* calls.
  base::Lock lock_;
};

}  // namespace OHOS::NWeb

#endif  // UTD_MIME_ADAPTER_IMPL_H
