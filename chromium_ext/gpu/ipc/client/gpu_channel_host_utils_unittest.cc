/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#include <ranges>

#include "gtest/gtest.h"
#include "testing/gmock/include/gmock/gmock.h"

#include "base/test/task_environment.h"
#include "mojo/public/cpp/bindings/associated_receiver.h"
#include "mojo/public/cpp/bindings/pending_associated_receiver.h"
#include "mojo/public/cpp/bindings/pending_associated_remote.h"
#include "mojo/public/cpp/bindings/shared_associated_remote.h"
#include "mojo/public/cpp/system/message_pipe.h"

#include "arkweb/build/features/features.h"
#include "gpu/config/gpu_feature_info.h"
#include "gpu/config/gpu_info.h"
#include "gpu/command_buffer/common/shared_image_capabilities.h"

#define private public
#define protected public
#include "gpu/ipc/client/gpu_channel_host.h"
#include "gpu/ipc/common/gpu_channel.mojom.h"
#include "gpu/ipc/common/mock_gpu_channel.h"
#include "arkweb/chromium_ext/gpu/ipc/client/gpu_channel_host_utils.h"
#undef protected
#undef private

namespace gpu {

using ::testing::_;

class GpuChannelHostUtilsTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}

    void SetUp() override
    {
        // Create a GpuChannelHost with a dummy message pipe so the constructor
        // succeeds and gpu_channel_ is initially bound. We manage its binding
        // state per-test via ResetChannelRemoteForTesting() and manual rebinding
        // to a MockGpuChannel receiver.
        mojo::ScopedMessagePipeHandle handle1;
        mojo::ScopedMessagePipeHandle handle2;
        mojo::CreateMessagePipe(nullptr, &handle1, &handle2);
        gpu::SharedImageCapabilities shared_image_capabilities;
        host_ = base::MakeRefCounted<GpuChannelHost>(
            /*channel_id=*/1, gpu::GPUInfo(), gpu::GpuFeatureInfo(),
            shared_image_capabilities, std::move(handle1),
            task_environment_.GetMainThreadTaskRunner());
        ASSERT_TRUE(host_);
    }

    void TearDown() override
    {
        // DestroyChannel calls Disconnect() on gpu_channel_, so it must be called
        // while the remote is still bound. ResetChannelRemoteForTesting() clears
        // the remote afterwards to prevent mojo calls during host_ teardown.
        if (host_ && host_->gpu_channel_.is_bound()) {
            host_->DestroyChannel();
        }
        if (host_) {
            host_->ResetChannelRemoteForTesting();
        }
        host_.reset();
        // Flush any pending deletion tasks (e.g. OnTaskRunnerDeleter for listener_).
        task_environment_.RunUntilIdle();
    }

    base::test::TaskEnvironment task_environment_ {
        base::test::TaskEnvironment::MainThreadType::IO,
        base::test::TaskEnvironment::ThreadPoolExecutionMode::QUEUED,
    };
    scoped_refptr<GpuChannelHost> host_;
};

// Test constructor: nullptr is stored as-is (no dereference, safe with raw_ptr)
TEST_F(GpuChannelHostUtilsTest, Constructor_NullptrStored)
{
    GpuChannelHostUtils utils(nullptr);
    EXPECT_EQ(utils.gpu_channel_Host_.get(), static_cast<GpuChannelHost*>(nullptr));
}

// Test constructor: non-null pointer is stored (no dereference in constructor)
TEST_F(GpuChannelHostUtilsTest, Constructor_StoresPointer)
{
    // Use a valid-looking but non-dereferenced pointer. raw_ptr assignment
    // without dereference is safe; we only verify storage, never dereference.
    GpuChannelHost* host = reinterpret_cast<GpuChannelHost*>(0x1234);
    GpuChannelHostUtils utils(host);
    // Note: raw_ptr may report on release in debug builds, but assignment is safe.
    EXPECT_EQ(utils.gpu_channel_Host_.get(), host);
}

#if BUILDFLAG(ARKWEB_BLANK_OPTIMIZE)
// Test SetBlanklessDumpInfo: verify method exists and is callable when flag is set.
// We cannot call it with an invalid host (would dereference), so just verify the
// method symbol exists by taking its address.
TEST_F(GpuChannelHostUtilsTest, SetBlanklessDumpInfo_MethodExists)
{
    auto methodPtr = &GpuChannelHostUtils::SetBlanklessDumpInfo;
    EXPECT_NE(methodPtr, nullptr);
}

// Branch 1: gpu_channel_ is unbound (reset) → SetBlanklessDumpInfo is a no-op,
// must not crash and must not dereference the remote.
TEST_F(GpuChannelHostUtilsTest, SetBlanklessDumpInfo_NullChannel_NoOp)
{
    // Ensure gpu_channel_ is unbound.
    host_->ResetChannelRemoteForTesting();
    ASSERT_FALSE(host_->gpu_channel_.is_bound());

    GpuChannelHostUtils utils(host_.get());
    // Should be a no-op: gpu_channel_ is falsy, the if-branch is not taken.
    EXPECT_NO_FATAL_FAILURE(utils.SetBlanklessDumpInfo(
        /*nweb_id=*/1, /*blankless_key=*/42, /*frame_sink_id=*/100,
        /*lcp_time=*/10, /*pref_hash=*/0));
}

// Branch 2: gpu_channel_ is bound to a MockGpuChannel → SetBlanklessDumpInfo
// forwards the call through mojo to the mock. Verify the mock receives the
// exact arguments.
TEST_F(GpuChannelHostUtilsTest, SetBlanklessDumpInfo_BoundChannel_ForwardsCall)
{
    // Reset the existing binding, then create a fresh associated remote/receiver
    // pair and bind host_->gpu_channel_ to a MockGpuChannel receiver.
    host_->ResetChannelRemoteForTesting();

    MockGpuChannel mock_channel;

    // Create a new pending remote/receiver pair and bind the SharedAssociatedRemote
    // to the remote end. The receiver end will be bound to the mock.
    mojo::PendingAssociatedRemote<mojom::GpuChannel> pending_remote;
    mojo::PendingAssociatedReceiver<mojom::GpuChannel> pending_receiver =
        pending_remote.InitWithNewEndpointAndPassReceiver();
    // The endpoint pair is not associated with any message pipe, so enable
    // unassociated usage; otherwise sending a message hits
    // CHECK(!handle_.pending_association()).
    pending_receiver.EnableUnassociatedUsage();

    host_->gpu_channel_.Bind(std::move(pending_remote),
                             task_environment_.GetMainThreadTaskRunner());
    ASSERT_TRUE(host_->gpu_channel_.is_bound());

    // Bind the pending receiver to the mock on the IO thread (main thread of
    // the task environment).
    mojo::AssociatedReceiver<mojom::GpuChannel> receiver(&mock_channel,
                                                std::move(pending_receiver));

    // Expect the forwarded call with the exact arguments we pass below.
    EXPECT_CALL(mock_channel,
                SetBlanklessDumpInfo(/*nweb_id=*/7, /*blankless_key=*/99,
                                     /*frame_sink_id=*/200, /*lcp_time=*/15,
                                     /*pref_hash=*/12345))
        .Times(1);

    GpuChannelHostUtils utils(host_.get());
    EXPECT_NO_FATAL_FAILURE(utils.SetBlanklessDumpInfo(
        /*nweb_id=*/7, /*blankless_key=*/99, /*frame_sink_id=*/200,
        /*lcp_time=*/15, /*pref_hash=*/12345));

    // Flush pending mojo tasks so the mock expectation is satisfied.
    task_environment_.RunUntilIdle();
    testing::Mock::VerifyAndClearExpectations(&mock_channel);
}
#endif // BUILDFLAG(ARKWEB_BLANK_OPTIMIZE)

} // namespace gpu
