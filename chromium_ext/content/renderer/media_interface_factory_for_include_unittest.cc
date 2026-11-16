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

#include "arkweb/build/features/features.h"
#include "build/build_config.h"

#if BUILDFLAG(ARKWEB_CUSTOM_VIDEO_PLAYER) || BUILDFLAG(ARKWEB_MEDIA_HLS)

#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/single_thread_task_runner.h"
#include "base/test/task_environment.h"
#include "base/time/time.h"
#include "arkweb/chromium_ext/media/base/media_player_url_params.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

// clang-format off
#define private public
#include "content/renderer/media/media_interface_factory.h"
#undef private
// clang-format on

namespace content {
namespace {

using ::testing::_;
using ::testing::Return;

class MockSingleThreadTaskRunner : public base::SingleThreadTaskRunner {
 public:
  MOCK_METHOD(bool,
              PostDelayedTask,
              (const base::Location&, base::OnceClosure, base::TimeDelta),
              (override));
  MOCK_METHOD(bool,
              PostNonNestableDelayedTask,
              (const base::Location&, base::OnceClosure, base::TimeDelta),
              (override));
  MOCK_METHOD(bool, RunsTasksInCurrentSequence, (), (const, override));
};

class MediaInterfaceFactoryForIncludeTest : public ::testing::Test {
 protected:
  void SetUp() override {
    task_runner_ = base::MakeRefCounted<MockSingleThreadTaskRunner>();
  }

  void BindDummyInterfaceFactory(MediaInterfaceFactory& factory) {
    mojo::Remote<media::mojom::InterfaceFactory> remote;
    unbound_receiver_ = remote.BindNewPipeAndPassReceiver();
    factory.media_interface_factory_ = std::move(remote);
  }

  media::MediaPlayerUrlParams MakeParams() {
    media::MediaPlayerUrlParams params;
    params.SetIsHls(true);
    return params;
  }

  base::test::TaskEnvironment task_environment_;
  scoped_refptr<MockSingleThreadTaskRunner> task_runner_;
  mojo::PendingReceiver<media::mojom::InterfaceFactory> unbound_receiver_;
};

#if BUILDFLAG(ARKWEB_CUSTOM_VIDEO_PLAYER)
TEST_F(MediaInterfaceFactoryForIncludeTest,
       CreateCustomMediaPlayerRenderer_OnCurrentThread_Forwards) {
  MediaInterfaceFactory factory(task_runner_, mojo::NullRemote());
  BindDummyInterfaceFactory(factory);

  EXPECT_CALL(*task_runner_, RunsTasksInCurrentSequence())
      .WillRepeatedly(Return(true));
  EXPECT_CALL(*task_runner_, PostDelayedTask(_, _, _)).Times(0);

  mojo::PendingRemote<media::mojom::CustomMediaPlayerRendererClientExtension>
      client_extension;
  mojo::PendingReceiver<media::mojom::Renderer> receiver;
  ASSERT_NO_FATAL_FAILURE(factory.CreateCustomMediaPlayerRenderer(
      std::move(client_extension), std::move(receiver), 1, MakeParams()));
}

TEST_F(MediaInterfaceFactoryForIncludeTest,
       CreateCustomMediaPlayerRenderer_OnOtherThread_PostsTask) {
  MediaInterfaceFactory factory(task_runner_, mojo::NullRemote());
  BindDummyInterfaceFactory(factory);

  EXPECT_CALL(*task_runner_, RunsTasksInCurrentSequence())
      .WillRepeatedly(Return(false));
  EXPECT_CALL(*task_runner_, PostDelayedTask(_, _, _)).WillOnce(Return(true));

  mojo::PendingRemote<media::mojom::CustomMediaPlayerRendererClientExtension>
      client_extension;
  mojo::PendingReceiver<media::mojom::Renderer> receiver;
  ASSERT_NO_FATAL_FAILURE(factory.CreateCustomMediaPlayerRenderer(
      std::move(client_extension), std::move(receiver), 1, MakeParams()));
}
#endif  // BUILDFLAG(ARKWEB_CUSTOM_VIDEO_PLAYER)

#if BUILDFLAG(ARKWEB_MEDIA_HLS)
TEST_F(MediaInterfaceFactoryForIncludeTest,
       CreateMediaPlayerRenderer_OnCurrentThread_Forwards) {
  MediaInterfaceFactory factory(task_runner_, mojo::NullRemote());
  BindDummyInterfaceFactory(factory);

  EXPECT_CALL(*task_runner_, RunsTasksInCurrentSequence())
      .WillRepeatedly(Return(true));
  EXPECT_CALL(*task_runner_, PostDelayedTask(_, _, _)).Times(0);

  mojo::PendingRemote<media::mojom::MediaPlayerRendererClientExtension>
      client_extension;
  mojo::PendingReceiver<media::mojom::Renderer> receiver;
  ASSERT_NO_FATAL_FAILURE(factory.CreateMediaPlayerRenderer(
      std::move(client_extension), std::move(receiver), 1, MakeParams()));
}

TEST_F(MediaInterfaceFactoryForIncludeTest,
       CreateMediaPlayerRenderer_OnOtherThread_PostsTask) {
  MediaInterfaceFactory factory(task_runner_, mojo::NullRemote());
  BindDummyInterfaceFactory(factory);

  EXPECT_CALL(*task_runner_, RunsTasksInCurrentSequence())
      .WillRepeatedly(Return(false));
  EXPECT_CALL(*task_runner_, PostDelayedTask(_, _, _)).WillOnce(Return(true));

  mojo::PendingRemote<media::mojom::MediaPlayerRendererClientExtension>
      client_extension;
  mojo::PendingReceiver<media::mojom::Renderer> receiver;
  ASSERT_NO_FATAL_FAILURE(factory.CreateMediaPlayerRenderer(
      std::move(client_extension), std::move(receiver), 1, MakeParams()));
}

TEST_F(MediaInterfaceFactoryForIncludeTest,
       CreateMediaPlayerRenderer_NullTaskRunner_ForwardsWithoutPost) {
  MediaInterfaceFactory factory(task_runner_, mojo::NullRemote());
  BindDummyInterfaceFactory(factory);
  factory.task_runner_ = nullptr;

  mojo::PendingRemote<media::mojom::MediaPlayerRendererClientExtension>
      client_extension;
  mojo::PendingReceiver<media::mojom::Renderer> receiver;
  ASSERT_NO_FATAL_FAILURE(factory.CreateMediaPlayerRenderer(
      std::move(client_extension), std::move(receiver), 1, MakeParams()));
}
#endif  // BUILDFLAG(ARKWEB_MEDIA_HLS)

}  // namespace
}  // namespace content

#endif  // BUILDFLAG(ARKWEB_CUSTOM_VIDEO_PLAYER) ||
        // BUILDFLAG(ARKWEB_MEDIA_HLS)
