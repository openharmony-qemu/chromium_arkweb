// Copyright (c) 2026 Huawei Device Co., Ltd. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef ARKWEB_CHROMIUM_EXT_NET_BASE_PRPP_REQUEST_CALLBACK_H_
#define ARKWEB_CHROMIUM_EXT_NET_BASE_PRPP_REQUEST_CALLBACK_H_

#include <memory>
#include <string>

#include "base/functional/callback_forward.h"

namespace ohos_prp_preload {
class PRRequestInfo;

using RepeatingUpdateResRequestInfoCallback = base::RepeatingCallback<void(
    const std::string& key,
    const std::shared_ptr<PRRequestInfo>& info)>;
}  // namespace ohos_prp_preload

#endif  // ARKWEB_CHROMIUM_EXT_NET_BASE_PRPP_REQUEST_CALLBACK_H_
