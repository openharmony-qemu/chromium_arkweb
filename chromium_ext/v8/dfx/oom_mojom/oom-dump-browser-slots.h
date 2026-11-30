/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef OOM_DUMP_BROWSER_SLOTS_H_
#define OOM_DUMP_BROWSER_SLOTS_H_

#include <cstdint>
#include <string>

namespace base::debug {

// OOM dump decision callback. Implemented by appkit, injected by the webview
// repository through the ArkWeb bridge during engine initialization
// (NWebEngineImpl::SetOOMDumpDecisionCallback). The browser-side OOM dump
// flow reads it via GetOOMDumpDecisionCallback and invokes it synchronously
// (must return quickly, runs on the browser main thread).
using OOMDumpDecisionCallback = bool (*)(int32_t pid, bool needDecreaseQuota,
                                         std::string& eventConfig);
void SetOOMDumpDecisionCallback(OOMDumpDecisionCallback callback);
OOMDumpDecisionCallback GetOOMDumpDecisionCallback();

using OutputFdCallback = int (*)(int32_t render_pid);
void SetOutputFdCallback(OutputFdCallback callback);
OutputFdCallback GetOutputFdCallback();

}  // namespace base::debug

#endif  // OOM_DUMP_BROWSER_SLOTS_H_
