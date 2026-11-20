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

#include "nweb_navigation_throttle_impl.h"

#include <vector>

namespace OHOS::NWeb {

void NWebNavigationThrottleImpl::SetHandler(
    std::shared_ptr<NWebNavigationThrottleHandler> handler)
{
    // Cancel all pending defers before replacing the handler: the old
    // handler's DEFER entries are orphans the new handler cannot resolve.
    std::vector<DeferResolutionSink> sinks;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (invalidated_) {
            return;
        }
        sinks.reserve(defers_.size());
        for (auto& [id, entry] : defers_) {
            if (!entry.resolved && entry.sink) {
                sinks.push_back(std::move(entry.sink));
            }
        }
        defers_.clear();
        handler_ = std::move(handler);
    }
    for (auto& sink : sinks) {
        sink(false);
    }
}

bool NWebNavigationThrottleImpl::HasHandler()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return handler_ != nullptr;
}

NWebThrottleAction NWebNavigationThrottleImpl::DispatchEvent(
    NWebThrottleStage stage, const NWebNavigationThrottleInfo& info,
    DeferResolutionSink deferSink, uint64_t& deferId)
{
    deferId = 0;
    std::shared_ptr<NWebNavigationThrottleHandler> handler;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (invalidated_ || !handler_) {
            return NWebThrottleAction::PROCEED;
        }
        handler = handler_;
        // Pre-allocate and register the defer entry *before* calling the
        // handler so that a synchronous callback.proceed()/cancel() from
        // JS can resolve it immediately (race fix). If the handler does
        // not return DEFER, the entry is removed below.
        deferId = next_defer_id_++;
        defers_[deferId] = DeferEntry{false, std::move(deferSink)};
    }
    // The handler is invoked without holding the lock: it calls back into the
    // application synchronously on the UI thread.
    NWebThrottleAction action = handler->OnThrottleEvent(stage, info, deferId);
    if (action != NWebThrottleAction::PROCEED &&
        action != NWebThrottleAction::CANCEL &&
        action != NWebThrottleAction::DEFER) {
        action = NWebThrottleAction::PROCEED;
    }
    if (action != NWebThrottleAction::DEFER) {
        // The handler did not defer. If it was already resolved
        // synchronously (e.g. callback.proceed() inside the JS callback),
        // the entry is marked resolved — leave it so ResolveDefer's
        // idempotency check works. Otherwise remove the unused entry.
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = defers_.find(deferId);
        if (it != defers_.end() && !it->second.resolved) {
            defers_.erase(it);
        }
        deferId = 0;
    } else {
        std::lock_guard<std::mutex> lock(mutex_);
        if (invalidated_) {
            // The Web was destroyed while the callback was running; treat
            // the event as if no handler had been registered.
            defers_.erase(deferId);
            deferId = 0;
            return NWebThrottleAction::PROCEED;
        }
    }
    return action;
}

bool NWebNavigationThrottleImpl::ResolveDefer(uint64_t deferId, bool proceed)
{
    DeferResolutionSink sink;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (invalidated_ || deferId == 0) {
            return false;
        }
        auto it = defers_.find(deferId);
        if (it == defers_.end()) {
            return false;
        }
        if (it->second.resolved) {
            // Only the first resolution wins.
            return false;
        }
        it->second.resolved = true;
        sink = it->second.sink;
    }
    if (sink) {
        sink(proceed);
    }
    return true;
}

void NWebNavigationThrottleImpl::InvalidateAll()
{
    // Collect pending sinks and cancel them outside the lock to avoid
    // re-entrancy: each sink posts a CancelFromDefer task to the UI thread.
    std::vector<DeferResolutionSink> sinks;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        invalidated_ = true;
        sinks.reserve(defers_.size());
        for (auto& [id, entry] : defers_) {
            if (!entry.resolved && entry.sink) {
                sinks.push_back(std::move(entry.sink));
            }
        }
        defers_.clear();
        handler_.reset();
    }
    for (auto& sink : sinks) {
        sink(false);
    }
}

}  // namespace OHOS::NWeb
