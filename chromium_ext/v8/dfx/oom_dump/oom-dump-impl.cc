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

#include "oom-dump-impl.h"
#include "v8-oom-dump.h"

#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <unordered_map>

#include "src/execution/isolate.h"
#include "src/heap/heap.h"
#include "src/heap/safepoint.h"
#include "arkweb/chromium_ext/v8/dfx/heap_dump/heap-dump.h"
#include "arkweb/chromium_ext/v8/dfx/heap_dump/heap-dump-log.h"

namespace v8 {
namespace dfx {

// ─── Callback slots ───

namespace {
std::atomic<OOMDumpCallback> g_oomDumpCallback{nullptr};
std::atomic<HeapThresholdCallback> g_heapThresholdCallback{nullptr};
}  // namespace

void SetOOMDumpCallback(OOMDumpCallback callback)
{
  g_oomDumpCallback.store(callback);
}

OOMDumpCallback GetOOMDumpCallback()
{
  return g_oomDumpCallback.load();
}

void SetHeapThresholdCallback(HeapThresholdCallback callback)
{
  g_heapThresholdCallback.store(callback);
}

// ─── Internal: heap usage ratio ───

static double GetOOMHeapUsageRatio(v8::Isolate* isolate, size_t maxOldGenSize)
{
  if (isolate == nullptr || maxOldGenSize == 0) {
    return 0.0;
  }
  auto* internalIsolate = reinterpret_cast<i::Isolate*>(isolate);
  return static_cast<double>(internalIsolate->heap()->OldGenerationCapacity()) /
         static_cast<double>(maxOldGenSize);
}

// ─── Threshold detection ───

namespace {

// Fixed thresholds: first crossing of each fires one dump. No reset (v1).
constexpr uint32_t OOM_THRESHOLDS[] = {85, 95};
constexpr size_t OOM_THRESHOLD_COUNT = sizeof(OOM_THRESHOLDS) / sizeof(OOM_THRESHOLDS[0]);
constexpr double PERCENT_BASE = 100.0;

// Per-isolate state: one "hasDumped" flag per threshold.
struct IsolateThresholdState {
  bool hasDumped[OOM_THRESHOLD_COUNT] = {false};
};

std::mutex g_stateMutex;
std::unordered_map<int, IsolateThresholdState> g_states;

}  // namespace

void CheckHeapUsageThreshold(v8::Isolate* isolate, size_t maxOldGenSize)
{
  if (isolate == nullptr) {
    return;
  }

  HeapThresholdCallback cb = g_heapThresholdCallback.load();
  if (cb == nullptr) {
    return;
  }

  double ratio = GetOOMHeapUsageRatio(isolate, maxOldGenSize);

  // Find the LOWEST newly-crossed threshold. Fire only that one.
  // Only consume the FIRED threshold (not all crossed) — this way, in a jump
  // scenario (e.g. 80%→96%), we fire 85% first, leaving 95% free so the
  // next GC can fire 95% (the closest-to-OOM snapshot is guaranteed).
  uint32_t firePct = 0;
  {
    std::lock_guard<std::mutex> lock(g_stateMutex);
    const int isolate_id = reinterpret_cast<i::Isolate*>(isolate)->id();
    auto& state = g_states[isolate_id];
    for (size_t i = 0; i < OOM_THRESHOLD_COUNT; i++) {
      if (!state.hasDumped[i] &&
          ratio >= static_cast<double>(OOM_THRESHOLDS[i]) / PERCENT_BASE) {
        state.hasDumped[i] = true;
        firePct = OOM_THRESHOLDS[i];
        break;  // Fire the lowest, stop immediately.
      }
    }
  }

  if (firePct > 0) {
    cb(isolate, firePct);
  }
}

void RemoveIsolateThresholdState(v8::Isolate* isolate)
{
  if (isolate == nullptr) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_stateMutex);
  g_states.erase(reinterpret_cast<i::Isolate*>(isolate)->id());
}

// ─── Fork + dump ───
// fd ownership: on success (pid > 0) the parent-side fd is closed here and
// the child writes into its own copy; on failure (-1) the fd is left OPEN —
// the caller must close it. A leaked fd must never survive: for the arkweb
// socket relay a leaked write end blocks the crashpad handler forever
// (EOF never arrives), and for the jsvm direct file fd the close-notify
// on the dump file never fires.
pid_t DumpHeapWithFork(Isolate* isolate, int fd) {
  if (isolate == nullptr || fd < 0) {
    return -1;
  }
  auto* internalIsolate = reinterpret_cast<i::Isolate*>(isolate);
  internalIsolate->heap()->MakeHeapIterable(i::CompleteSweepingReason::kHeapObjectIterator);

  // Enter safepoint BEFORE fork: fork only copies the calling thread.
  // Without this, the child's HeapDumper SafepointScope would wait for
  // non-existent background threads → deadlock.
  i::SafepointScope scope(internalIsolate, i::kGlobalSafepointForSharedSpaceIsolate);

  pid_t pid = fork();
  if (pid < 0) {
    return -1;
  }

  if (pid > 0) {
    return pid;
  }

  // Child: only the calling thread survives. Dump rawheap and exit.
  DumpHeapAfterOOMWithSocket(internalIsolate->heap(), fd);
  _exit(0);
}

}  // namespace dfx
}  // namespace v8
