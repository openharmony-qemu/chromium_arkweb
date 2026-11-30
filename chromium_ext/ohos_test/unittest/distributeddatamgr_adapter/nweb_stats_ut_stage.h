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

#ifndef CHROMIUM_EXT_OHOS_TEST_UNITTEST_DISTRIBUTEDDATAMGR_ADAPTER_NWEB_STATS_UT_STAGE_H_
#define CHROMIUM_EXT_OHOS_TEST_UNITTEST_DISTRIBUTEDDATAMGR_ADAPTER_NWEB_STATS_UT_STAGE_H_

#include <string>

namespace nweb_stats_ut {

enum class AbilityRuntimeStage {
  kOk,
  kCacheDirError,
  kMissingWebDir,
  kBundleNameError,
  kAreaModeError,
};

inline AbilityRuntimeStage g_stage = AbilityRuntimeStage::kOk;
inline std::string g_cache_root;

inline bool g_fail_create_predicates = false;
inline bool g_fail_create_value_object = false;
inline bool g_fail_create_values_bucket = false;

}  // namespace nweb_stats_ut

#endif  // CHROMIUM_EXT_OHOS_TEST_UNITTEST_DISTRIBUTEDDATAMGR_ADAPTER_NWEB_STATS_UT_STAGE_H_
