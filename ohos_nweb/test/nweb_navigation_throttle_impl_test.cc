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

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>

#include "nweb_navigation_throttle_impl.h"

namespace OHOS::NWeb {
namespace {

using testing::_;
using testing::Return;

class MockThrottleHandler : public NWebNavigationThrottleHandler {
public:
    MOCK_METHOD(NWebThrottleAction, OnThrottleEvent,
                (NWebThrottleStage stage,
                 const NWebNavigationThrottleInfo& info, uint64_t deferId),
                (override));
};

NWebNavigationThrottleInfo MakeInfo()
{
    NWebNavigationThrottleInfo info;
    info.url = "https://example.com/";
    info.isMainFrame = true;
    return info;
}

// AC-1.4 / BR-1: register, overwrite, and clear semantics.
TEST(NWebNavigationThrottleImplTest, SetOverwriteClear)
{
    NWebNavigationThrottleImpl registry;
    ASSERT_FALSE(registry.HasHandler());

    auto first = std::make_shared<MockThrottleHandler>();
    EXPECT_CALL(*first, OnThrottleEvent(_, _, _))
        .WillOnce(Return(NWebThrottleAction::PROCEED));
    registry.SetHandler(first);
    ASSERT_TRUE(registry.HasHandler());

    uint64_t deferId = 0;
    EXPECT_EQ(registry.DispatchEvent(NWebThrottleStage::WILL_START_REQUEST,
                                     MakeInfo(), DeferResolutionSink(), deferId),
              NWebThrottleAction::PROCEED);

    // Overwrite: the first handler must not be called anymore.
    auto second = std::make_shared<MockThrottleHandler>();
    EXPECT_CALL(*second, OnThrottleEvent(_, _, _))
        .WillOnce(Return(NWebThrottleAction::CANCEL));
    registry.SetHandler(second);
    EXPECT_EQ(registry.DispatchEvent(NWebThrottleStage::WILL_START_REQUEST,
                                     MakeInfo(), DeferResolutionSink(), deferId),
              NWebThrottleAction::CANCEL);

    // Clear: no handler means PROCEED short-circuit.
    registry.SetHandler(nullptr);
    EXPECT_FALSE(registry.HasHandler());
    EXPECT_EQ(registry.DispatchEvent(NWebThrottleStage::WILL_START_REQUEST,
                                     MakeInfo(), DeferResolutionSink(), deferId),
              NWebThrottleAction::PROCEED);
}

// AC-5.1/5.2/5.3/5.5/5.6 / BR-4: defer id generation and first-resolution-wins.
TEST(NWebNavigationThrottleImplTest, DeferStateMachine)
{
    NWebNavigationThrottleImpl registry;
    auto handler = std::make_shared<MockThrottleHandler>();
    registry.SetHandler(handler);

    int forwarded = 0;
    bool forwardedProceed = false;
    DeferResolutionSink sink = [&forwarded, &forwardedProceed](bool proceed) {
        ++forwarded;
        forwardedProceed = proceed;
    };

    uint64_t deferId = 0;
    EXPECT_CALL(*handler, OnThrottleEvent(_, _, _))
        .WillOnce(Return(NWebThrottleAction::DEFER));
    EXPECT_EQ(registry.DispatchEvent(NWebThrottleStage::WILL_REDIRECT_REQUEST,
                                     MakeInfo(), sink, deferId),
              NWebThrottleAction::DEFER);
    EXPECT_NE(deferId, 0u);

    // First resolution wins; repeated calls are ignored (AC-5.6).
    EXPECT_TRUE(registry.ResolveDefer(deferId, true));
    EXPECT_FALSE(registry.ResolveDefer(deferId, true));
    EXPECT_FALSE(registry.ResolveDefer(deferId, false));
    EXPECT_EQ(forwarded, 1);
    EXPECT_TRUE(forwardedProceed);

    // Unknown ids are ignored (AC-5.5: never deferred).
    EXPECT_FALSE(registry.ResolveDefer(deferId + 100, false));

    // A second DEFER gets a fresh, distinct id (monotonic counter).
    uint64_t secondId = 0;
    EXPECT_CALL(*handler, OnThrottleEvent(_, _, _))
        .WillOnce(Return(NWebThrottleAction::DEFER));
    EXPECT_EQ(registry.DispatchEvent(NWebThrottleStage::WILL_PROCESS_RESPONSE,
                                     MakeInfo(), sink, secondId),
              NWebThrottleAction::DEFER);
    EXPECT_NE(secondId, deferId);
    EXPECT_TRUE(registry.ResolveDefer(secondId, false));
}

// AC-5.4 / BR-5: invalidation closes every pending defer.
TEST(NWebNavigationThrottleImplTest, GenerationInvalidate)
{
    NWebNavigationThrottleImpl registry;
    auto handler = std::make_shared<MockThrottleHandler>();
    registry.SetHandler(handler);

    uint64_t deferId = 0;
    EXPECT_CALL(*handler, OnThrottleEvent(_, _, _))
        .WillOnce(Return(NWebThrottleAction::DEFER));
    EXPECT_EQ(registry.DispatchEvent(NWebThrottleStage::WILL_START_REQUEST,
                                     MakeInfo(), DeferResolutionSink(), deferId),
              NWebThrottleAction::DEFER);

    registry.InvalidateAll();

    // Destroyed: resolution and re-registration are safely ignored.
    EXPECT_FALSE(registry.ResolveDefer(deferId, true));
    EXPECT_FALSE(registry.HasHandler());
    registry.SetHandler(handler);
    EXPECT_FALSE(registry.HasHandler());
    EXPECT_EQ(registry.DispatchEvent(NWebThrottleStage::WILL_START_REQUEST,
                                     MakeInfo(), DeferResolutionSink(), deferId),
              NWebThrottleAction::PROCEED);
}

// AC-6.3 / EX-3: invalid action values normalize to PROCEED.
TEST(NWebNavigationThrottleImplTest, InvalidActionNormalized)
{
    NWebNavigationThrottleImpl registry;
    auto handler = std::make_shared<MockThrottleHandler>();
    registry.SetHandler(handler);

    uint64_t deferId = 0;
    EXPECT_CALL(*handler, OnThrottleEvent(_, _, _))
        .WillOnce(Return(static_cast<NWebThrottleAction>(99)));
    EXPECT_EQ(registry.DispatchEvent(NWebThrottleStage::WILL_START_REQUEST,
                                     MakeInfo(), DeferResolutionSink(), deferId),
              NWebThrottleAction::PROCEED);
    EXPECT_EQ(deferId, 0u);
}

}  // namespace
}  // namespace OHOS::NWeb
