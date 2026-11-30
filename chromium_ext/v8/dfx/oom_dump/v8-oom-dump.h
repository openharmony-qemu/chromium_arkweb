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

#ifndef V8_OOM_DUMP_H_
#define V8_OOM_DUMP_H_

#include <cstdint>
#include <sys/types.h>

#include "v8config.h"

namespace v8 {
class Isolate;

namespace dfx {

// Fatal-point OOM dump hook. The caller (heap fatal path) provides an
// eventConfig buffer (size passed alongside) the callback fills with config
// data obtained from the dump decision callback, so the data can be passed
// on to the OOM error report without process-wide state.
// Buffer contract: no writes past eventConfigBufSize; null-terminated on
// return (the caller also forces the last byte afterwards as defense in depth).
using OOMDumpCallback = void (*)(Isolate* isolate, char* eventConfig, int32_t eventConfigBufSize);
V8_EXPORT JSVM_EXPORT void SetOOMDumpCallback(OOMDumpCallback callback);
OOMDumpCallback GetOOMDumpCallback();

using HeapThresholdCallback = void (*)(Isolate* isolate, uint32_t thresholdPct);
void SetHeapThresholdCallback(HeapThresholdCallback callback);

// Fork-based fatal OOM dump: the forked child writes the rawheap into its
// inherited copy of fd and exits. The CALLER retains ownership of fd and
// must close its copy when done.
V8_EXPORT JSVM_EXPORT pid_t DumpHeapWithFork(Isolate* isolate, int fd);

}  // namespace dfx
}  // namespace v8

#endif  // V8_OOM_DUMP_H_
