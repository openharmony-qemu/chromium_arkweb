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

#ifndef NWEB_NAVIGATION_THROTTLE_IMPL_H
#define NWEB_NAVIGATION_THROTTLE_IMPL_H

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>

#include "nweb.h"

namespace OHOS::NWeb {

// Downstream resolution channel for a deferred navigation. Provided by the
// Chromium-side throttle together with each DEFER event; invoked on the
// calling thread of ResolveDefer after the defer id passes registry
// validation. The sink is responsible for posting the resolution to the UI
// thread. Type-erased so this layer stays independent of Chromium types.
using DeferResolutionSink = std::function<void(bool proceed)>;

// Per-NWeb navigation throttle registry: at most one handler takes effect;
// setting a new one overwrites the previous one, and setting nullptr clears
// it. Owns the defer-id state machine: ids are monotonically increasing per
// instance, the first resolution wins, and all pending ids are invalidated
// when the Web is destroyed.
class NWebNavigationThrottleImpl {
public:
    NWebNavigationThrottleImpl() = default;
    ~NWebNavigationThrottleImpl() = default;

    // Registers (or clears) the throttle handler. Thread-safe: called on the
    // JS thread via NAPI; event dispatch happens on the UI thread.
    void SetHandler(std::shared_ptr<NWebNavigationThrottleHandler> handler);

    // Fast path check used by the navigation hot path short-circuit.
    bool HasHandler();

    // Dispatches a throttle event synchronously to the registered handler.
    // Normalizes invalid action values to PROCEED. When DEFER is returned,
    // generates and registers a defer id reported via deferId and binds
    // deferSink to it; resolving that id later forwards to deferSink.
    NWebThrottleAction DispatchEvent(NWebThrottleStage stage,
        const NWebNavigationThrottleInfo& info, DeferResolutionSink deferSink,
        uint64_t& deferId);

    // Resolves a deferred navigation. Returns true when the resolution was
    // forwarded to the per-defer sink (first resolution wins); subsequent
    // calls and calls after invalidation are safely ignored.
    bool ResolveDefer(uint64_t deferId, bool proceed);

    // Invalidates all pending defers. Called when the Web is destroyed;
    // no defer can be resolved afterwards.
    void InvalidateAll();

private:
    struct DeferEntry {
        bool resolved = false;
        DeferResolutionSink sink;
    };

    std::mutex mutex_;
    std::shared_ptr<NWebNavigationThrottleHandler> handler_;
    uint64_t next_defer_id_ = 1;  // 0 is reserved as invalid
    std::unordered_map<uint64_t, DeferEntry> defers_;
    bool invalidated_ = false;
};

}  // namespace OHOS::NWeb

#endif  // NWEB_NAVIGATION_THROTTLE_IMPL_H
