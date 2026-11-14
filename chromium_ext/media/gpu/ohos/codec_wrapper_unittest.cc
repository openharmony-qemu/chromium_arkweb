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

#include "base/task/sequenced_task_runner.h"
#include "base/test/mock_callback.h"
#include "base/test/task_environment.h"
#include "base/threading/thread.h"
#include "base/time/time.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

#if BUILDFLAG(ARKWEB_TEST)
#define private public
#include "arkweb/chromium_ext/media/gpu/ohos/codec_wrapper.h"
#define ARKWEB_TEST_INCLUDE
#include "arkweb/chromium_ext/media/gpu/ohos/codec_wrapper.cc"
#undef ARKWEB_TEST_INCLUDE
#undef private
#else
#include "arkweb/chromium_ext/media/gpu/ohos/codec_wrapper.h"
#endif  // ARKWEB_TEST

using testing::_;
using testing::DoAll;
using testing::NiceMock;
using testing::Return;
using testing::SetArgPointee;

namespace media {

class MockMediaCodecDecoderAdapter : public MediaCodecDecoderAdapter {
 public:
  MOCK_METHOD(DecoderAdapterCode,
              CreateVideoDecoderByMime,
              (const std::string& mime),
              (override));
  MOCK_METHOD(DecoderAdapterCode,
              CreateVideoDecoderByName,
              (const std::string& name),
              (override));
  MOCK_METHOD(DecoderAdapterCode,
              ConfigureDecoder,
              (std::shared_ptr<DecoderFormatAdapter> adapter),
              (override));
  MOCK_METHOD(DecoderAdapterCode,
              SetParameterDecoder,
              (std::shared_ptr<DecoderFormatAdapter> adapter),
              (override));
  MOCK_METHOD(DecoderAdapterCode, SetOutputSurface, (void* window), (override));
  MOCK_METHOD(DecoderAdapterCode, PrepareDecoder, (), (override));
  MOCK_METHOD(DecoderAdapterCode, StartDecoder, (), (override));
  MOCK_METHOD(DecoderAdapterCode, StopDecoder, (), (override));
  MOCK_METHOD(DecoderAdapterCode, FlushDecoder, (), (override));
  MOCK_METHOD(DecoderAdapterCode, ReleaseDecoder, (), (override));
  MOCK_METHOD(DecoderAdapterCode, ResetDecoder, (), (override));
  MOCK_METHOD(DecoderAdapterCode,
              QueueInputBufferDec,
              (uint32_t, int64_t, int32_t, int32_t, BufferFlag),
              (override));
  MOCK_METHOD(DecoderAdapterCode,
              GetOutputFormatDec,
              (std::shared_ptr<DecoderFormatAdapter> format),
              (override));
  MOCK_METHOD(DecoderAdapterCode,
              ReleaseOutputBufferDec,
              (uint32_t, bool),
              (override));
  MOCK_METHOD(DecoderAdapterCode,
              SetCallbackDec,
              (std::shared_ptr<DecoderCallbackAdapter> adapter),
              (override));
  MOCK_METHOD(DecoderAdapterCode,
              SetDecryptionConfig,
              (void*, bool),
              (override));
  MOCK_METHOD(DecoderAdapterCode,
              SetAVCencInfo,
              (uint32_t, const std::shared_ptr<AudioCencInfoAdapter>),
              (override));
};

class MockDecoderBridgeSignal : public DecoderBridgeSignal {
 public:
  MOCK_METHOD(void, pop, (), ());
  MOCK_METHOD(bool, isOnError, (), ());
  MOCK_METHOD(bool, isDecoderFlushing, (), ());
  MOCK_METHOD(size_t, size, (), ());
  MOCK_METHOD(uint32_t, front_inputBufferIndex, (), ());
  MOCK_METHOD(OhosBuffer, front_inputBuffer, (), ());
  MOCK_METHOD(bool, empty, (), ());
  MOCK_METHOD(int64_t, front_outputBufferInfo_presentationTimeUs, (), ());
  MOCK_METHOD(uint32_t, front_outputBufferIndex, (), ());
  MOCK_METHOD(BufferFlag, front_outputBufferFlag, (), ());
  MOCK_METHOD(void,
              swap_inputQueue_,
              (std::queue<VideoBridgeDecoderInputBuffer>&),
              ());
  MOCK_METHOD(void,
              swap_outputQueue_,
              (std::queue<VideoBridgeDecoderOutputBuffer>&),
              ());
};

class CodecWrapperTest : public testing::Test {
 public:
  void SetUp() override {
    task_runner_ = base::SequencedTaskRunner::GetCurrentDefault();
    mock_adapter_ = std::make_unique<NiceMock<MockMediaCodecDecoderAdapter>>();
    signal_ = std::make_shared<NiceMock<MockDecoderBridgeSignal>>();
    VideoBridgeCodecConfig config;
    config.codec = media::VideoCodec::kH264;
    config.on_buffers_available_cb = base::DoNothing();
    bridge_ = MediaCodecDecoderBridgeImpl::CreateVideoDecoder(config);
    adapter_ = mock_adapter_.get();
    bridge_->videoDecoder_ = std::move(mock_adapter_);
    bridge_->signal_ = signal_;
    DecoderFormat format;
    format.width = 640;
    format.height = 480;
    format.frameRate = 30.0;
    bridge_->ConfigureBridgeDecoder(
        format, base::SequencedTaskRunner::GetCurrentDefault());
    bridge_->isRunning_ = true;
    surface_bundle_ = base::MakeRefCounted<CodecSurfaceBundle>();
    CodecSurfacePair codec_surface_pair = {std::move(bridge_), surface_bundle_};
    wrapper_ = std::make_unique<CodecWrapper>(std::move(codec_surface_pair),
                                              output_buffer_release_cb_.Get(),
                                              task_runner_);
    std::vector<uint8_t> data = {0x00, 0x00, 0x01, 0x67, 0x42, 0x80, 0x0a, 0xff,
                                 0xe1, 0x00, 0x19, 0x67, 0x42, 0x80, 0x0a};
    fake_decoder_buffer_ = DecoderBuffer::CopyFrom(data);
  }

  void TearDown() override {
    if (wrapper_) {
      wrapper_.reset();
    }
    mock_adapter_.reset();
    signal_.reset();
    bridge_.reset();
    surface_bundle_.reset();
  }

  // The bridge rejects a null presentation_time, so the helper passes a
  // local TimeDelta.
  std::unique_ptr<CodecOutputBuffer> DequeueCodecOutputBuffer() {
    base::TimeDelta presentation_time;
    std::unique_ptr<CodecOutputBuffer> codec_buffer;
    wrapper_->DequeueOutputBuffer(&presentation_time, nullptr, &codec_buffer);
    return codec_buffer;
  }

  scoped_refptr<DecoderBuffer> CreateNormalBuffer() {
    std::vector<uint8_t> data = {0x00, 0x00, 0x01, 0x67, 0x42, 0x80, 0x0a, 0xff,
                                 0xe1, 0x00, 0x19, 0x67, 0x42, 0x80, 0x0a};
    return DecoderBuffer::CopyFrom(data);
  }

 protected:
  scoped_refptr<base::SequencedTaskRunner> task_runner_;
  base::test::TaskEnvironment task_environment_;
  std::unique_ptr<MediaCodecDecoderBridgeImpl> bridge_;
  scoped_refptr<CodecSurfaceBundle> surface_bundle_;
  testing::NiceMock<base::MockCallback<CodecWrapper::OutputReleasedCB>>
      output_buffer_release_cb_;
  std::unique_ptr<CodecWrapper> wrapper_;
  std::shared_ptr<NiceMock<MockDecoderBridgeSignal>> signal_;
  std::unique_ptr<NiceMock<MockMediaCodecDecoderAdapter>> mock_adapter_;
  scoped_refptr<DecoderBuffer> fake_decoder_buffer_;
  MockMediaCodecDecoderAdapter* adapter_;
  std::vector<uint8_t> input_buffer_storage_;

  // Push an input buffer onto signal_->inputQueue_ so the bridge can
  // QueueInputBuffer.  The bridge reads inputQueue_ directly (not through
  // mock getter methods) and copies data via memcpy_s, so the OhosBuffer
  // must have a valid addr and sufficient bufferSize.
  void PushInputBuffer(uint32_t index = 0) {
    PushInputBufferTo(signal_, index);
  }

  // Push an input buffer onto an arbitrary signal's inputQueue_.
  void PushInputBufferTo(
      const std::shared_ptr<NiceMock<MockDecoderBridgeSignal>>& signal,
      uint32_t index = 0) {
    if (input_buffer_storage_.empty()) {
      input_buffer_storage_.resize(4096, 0);
    }
    VideoBridgeDecoderInputBuffer buf;
    buf.inputBufferIndex = index;
    buf.inputBuffer.addr = input_buffer_storage_.data();
    buf.inputBuffer.bufferSize =
        static_cast<uint32_t>(input_buffer_storage_.size());
    signal->inputQueue_.push(buf);
  }

  // Push an output buffer onto signal_->outputQueue_ so the bridge can
  // DequeueOutputBuffer.  The bridge reads outputQueue_ directly.
  void PushOutputBuffer(uint32_t index = 0,
                        BufferFlag flag = BufferFlag::CODEC_BUFFER_FLAG_NONE,
                        int64_t timestamp_us = 1000) {
    PushOutputBufferTo(signal_, index, flag, timestamp_us);
  }

  // Push an output buffer onto an arbitrary signal's outputQueue_.
  void PushOutputBufferTo(
      const std::shared_ptr<NiceMock<MockDecoderBridgeSignal>>& signal,
      uint32_t index = 0,
      BufferFlag flag = BufferFlag::CODEC_BUFFER_FLAG_NONE,
      int64_t timestamp_us = 1000) {
    VideoBridgeDecoderOutputBuffer buf;
    buf.outputBufferIndex = index;
    buf.outputBufferFlag = flag;
    buf.outputBufferInfo.presentationTimeUs = timestamp_us;
    signal->outputQueue_.push(buf);
  }

  // Builds a second independent CodecWrapper with its own bridge/mock
  // adapter/signal, so tests can exercise alternate constructor arguments
  // (release task runner / release callback) without touching wrapper_.
  struct ExtraWrapper {
    std::unique_ptr<CodecWrapper> wrapper;
    NiceMock<MockMediaCodecDecoderAdapter>* adapter = nullptr;
    std::shared_ptr<NiceMock<MockDecoderBridgeSignal>> signal;
  };

  ExtraWrapper MakeWrapper(
      scoped_refptr<base::SequencedTaskRunner> release_task_runner,
      CodecWrapper::OutputReleasedCB output_buffer_release_cb) {
    ExtraWrapper harness;
    auto adapter = std::make_unique<NiceMock<MockMediaCodecDecoderAdapter>>();
    harness.adapter = adapter.get();
    harness.signal = std::make_shared<NiceMock<MockDecoderBridgeSignal>>();
    VideoBridgeCodecConfig config;
    config.codec = media::VideoCodec::kH264;
    config.on_buffers_available_cb = base::DoNothing();
    auto bridge = MediaCodecDecoderBridgeImpl::CreateVideoDecoder(config);
    bridge->videoDecoder_ = std::move(adapter);
    bridge->signal_ = harness.signal;
    DecoderFormat format;
    format.width = 640;
    format.height = 480;
    format.frameRate = 30.0;
    bridge->ConfigureBridgeDecoder(
        format, base::SequencedTaskRunner::GetCurrentDefault());
    bridge->isRunning_ = true;
    CodecSurfacePair codec_surface_pair = {
        std::move(bridge), base::MakeRefCounted<CodecSurfaceBundle>()};
    harness.wrapper = std::make_unique<CodecWrapper>(
        std::move(codec_surface_pair), output_buffer_release_cb,
        release_task_runner);
    return harness;
  }

  // Dequeue a CodecOutputBuffer from an arbitrary wrapper. The bridge
  // rejects a null presentation_time, so the helper passes a local TimeDelta.
  std::unique_ptr<CodecOutputBuffer> DequeueCodecOutputBufferFrom(
      CodecWrapper* wrapper) {
    base::TimeDelta presentation_time;
    std::unique_ptr<CodecOutputBuffer> codec_buffer;
    wrapper->DequeueOutputBuffer(&presentation_time, nullptr, &codec_buffer);
    return codec_buffer;
  }
};

TEST_F(CodecWrapperTest, TakeCodecSurfacePair) {
  auto pair1 = wrapper_->TakeCodecSurfacePair();
  ASSERT_TRUE(pair1.first != nullptr);

  auto pair2 = wrapper_->TakeCodecSurfacePair();
  ASSERT_TRUE(pair2.first == nullptr);
}

TEST_F(CodecWrapperTest, HasUnreleasedOutputBuffers) {
  ASSERT_FALSE(wrapper_->HasUnreleasedOutputBuffers());
}

TEST_F(CodecWrapperTest, FlushInvalidatesCodecOutputBuffers001) {
  EXPECT_CALL(*adapter_, FlushDecoder())
      .WillOnce(Return(DecoderAdapterCode::DECODER_ERROR));
  ASSERT_FALSE(wrapper_->Flush());
  ASSERT_FALSE(wrapper_->HasUnreleasedOutputBuffers());
}

TEST_F(CodecWrapperTest, FlushInvalidatesCodecOutputBuffers002) {
  EXPECT_TRUE(wrapper_->IsFlushed());
  EXPECT_CALL(*adapter_, FlushDecoder())
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_CALL(*adapter_, StartDecoder())
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  ASSERT_TRUE(wrapper_->Flush());
  ASSERT_TRUE(wrapper_->IsFlushed());
  ASSERT_FALSE(wrapper_->HasUnreleasedOutputBuffers());
}

TEST_F(CodecWrapperTest, QueueInputBuffer) {
  auto eos = DecoderBuffer::CreateEOSBuffer();
  ASSERT_TRUE(wrapper_->QueueInputBuffer(*eos) ==
              CodecWrapper::QueueStatus::kOk);
}

TEST_F(CodecWrapperTest, DequeueOutputBuffer_ElidedEosPending) {
  auto eos = DecoderBuffer::CreateEOSBuffer();
  ASSERT_EQ(wrapper_->QueueInputBuffer(*eos), CodecWrapper::QueueStatus::kOk);

  base::TimeDelta presentation_time;
  bool end_of_stream = false;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  auto result = wrapper_->DequeueOutputBuffer(&presentation_time,
                                              &end_of_stream, &codec_buffer);

  ASSERT_EQ(result, CodecWrapper::DequeueStatus::kOk);
  ASSERT_TRUE(end_of_stream);
  ASSERT_TRUE(wrapper_->IsDrained());
}

#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
TEST_F(CodecWrapperTest, SetSurfaceInvalidatesCodecOutputBuffers) {
  ASSERT_FALSE(
      wrapper_->SetSurface(base::MakeRefCounted<CodecSurfaceBundle>()));

  int32_t value = 1;
  intptr_t int_as_ptr = reinterpret_cast<intptr_t>(&value);
  void* window = reinterpret_cast<void*>(int_as_ptr);
  auto surface_bundle = base::MakeRefCounted<CodecSurfaceBundle>();
  surface_bundle->ohos_native_window_ = window;

  ON_CALL(*adapter_, SetOutputSurface(_))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_OK));
  ASSERT_TRUE(surface_bundle != nullptr);
  ASSERT_TRUE(wrapper_->SetSurface(surface_bundle));
}

TEST_F(CodecWrapperTest, SetVideoSurface) {
  int32_t widget_id = -1;
  ASSERT_NO_FATAL_FAILURE({ wrapper_->SetVideoSurface(widget_id, false); });
}
#endif  // ARKWEB_VIDEO_ASSISTANT

TEST_F(CodecWrapperTest, DiscardOutputBuffers) {
  ASSERT_NO_FATAL_FAILURE(wrapper_->DiscardOutputBuffers());
  EXPECT_FALSE(wrapper_->HasUnreleasedOutputBuffers());
}

#if BUILDFLAG(ARKWEB_MEDIA_DMABUF)
TEST_F(CodecWrapperTest, RecycleDmaBuffer) {
  ASSERT_NO_FATAL_FAILURE(wrapper_->RecycleDmaBuffer());
}

TEST_F(CodecWrapperTest, ResumeDmaBuffer) {
  ASSERT_NO_FATAL_FAILURE(wrapper_->ResumeDmaBuffer());
}
#endif  // ARKWEB_MEDIA_DMABUF

TEST_F(CodecWrapperTest, SurfaceBundle) {
  auto surface_bundle = wrapper_->SurfaceBundle();
  EXPECT_NE(surface_bundle, nullptr);
}

TEST_F(CodecWrapperTest, SetDecryptionConfig) {
  void* session = nullptr;
  bool isSecure = true;
  EXPECT_CALL(*adapter_, SetDecryptionConfig(session, isSecure))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  auto result = wrapper_->SetDecryptionConfig(session, isSecure);
  EXPECT_TRUE(result);
}

TEST_F(CodecWrapperTest, QueueInputBuffer_EOSBuffer_StateTransition) {
  auto eos = DecoderBuffer::CreateEOSBuffer();
  auto status = wrapper_->QueueInputBuffer(*eos);
  EXPECT_EQ(status, CodecWrapper::QueueStatus::kOk);
  EXPECT_TRUE(wrapper_->IsDraining());
  EXPECT_FALSE(wrapper_->IsDrained());
}

TEST_F(CodecWrapperTest, QueueInputBuffer_EOSBuffer_FromFlushedState) {
  auto eos = DecoderBuffer::CreateEOSBuffer();
  wrapper_->Flush();

  auto status = wrapper_->QueueInputBuffer(*eos);
  EXPECT_EQ(status, CodecWrapper::QueueStatus::kOk);
  EXPECT_TRUE(wrapper_->IsDraining());
}

TEST_F(CodecWrapperTest, QueueInputBuffer_EOSBuffer_FromDrainedState) {
  auto eos1 = DecoderBuffer::CreateEOSBuffer();
  wrapper_->QueueInputBuffer(*eos1);

  base::TimeDelta presentation_time;
  bool end_of_stream = false;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  wrapper_->DequeueOutputBuffer(&presentation_time, &end_of_stream,
                                &codec_buffer);
  EXPECT_TRUE(wrapper_->IsDrained());

  auto eos2 = DecoderBuffer::CreateEOSBuffer();
  auto status = wrapper_->QueueInputBuffer(*eos2);
  EXPECT_EQ(status, CodecWrapper::QueueStatus::kOk);
  EXPECT_TRUE(wrapper_->IsDraining());
}

TEST_F(CodecWrapperTest, DequeueOutputBuffer_AfterEOS) {
  auto eos = DecoderBuffer::CreateEOSBuffer();
  wrapper_->QueueInputBuffer(*eos);

  base::TimeDelta presentation_time;
  bool end_of_stream = false;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  auto status = wrapper_->DequeueOutputBuffer(&presentation_time,
                                              &end_of_stream, &codec_buffer);

  EXPECT_EQ(status, CodecWrapper::DequeueStatus::kOk);
  EXPECT_TRUE(end_of_stream);
  EXPECT_TRUE(wrapper_->IsDrained());
}

TEST_F(CodecWrapperTest, DequeueOutputBuffer_NoBufferAvailable) {
  base::TimeDelta presentation_time;
  bool end_of_stream = false;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  auto status = wrapper_->DequeueOutputBuffer(&presentation_time,
                                              &end_of_stream, &codec_buffer);

  EXPECT_EQ(status, CodecWrapper::DequeueStatus::kTryAgainLater);
}

TEST_F(CodecWrapperTest, CodecOutputBuffer_AfterEOS) {
  auto eos = DecoderBuffer::CreateEOSBuffer();
  wrapper_->QueueInputBuffer(*eos);

  base::TimeDelta presentation_time;
  bool end_of_stream = false;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  wrapper_->DequeueOutputBuffer(&presentation_time, &end_of_stream,
                                &codec_buffer);

  EXPECT_TRUE(end_of_stream);
  EXPECT_FALSE(wrapper_->IsDraining());
  EXPECT_TRUE(wrapper_->IsDrained());
}

TEST_F(CodecWrapperTest, CodecOutputBuffer_PresentationTime) {
  auto eos = DecoderBuffer::CreateEOSBuffer();
  wrapper_->QueueInputBuffer(*eos);

  base::TimeDelta presentation_time;
  bool end_of_stream = false;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  wrapper_->DequeueOutputBuffer(&presentation_time, &end_of_stream,
                                &codec_buffer);

  EXPECT_TRUE(end_of_stream);
}

TEST_F(CodecWrapperTest, SetSurface_WithNullptr) {
  ASSERT_NO_FATAL_FAILURE({
    auto result = wrapper_->SetSurface(nullptr);
    EXPECT_FALSE(result);
  });
}

TEST_F(CodecWrapperTest, SetSurface_WithValidBundle) {
  int32_t value = 1;
  intptr_t int_as_ptr = reinterpret_cast<intptr_t>(&value);
  void* window = reinterpret_cast<void*>(int_as_ptr);
  auto surface_bundle = base::MakeRefCounted<CodecSurfaceBundle>();
  surface_bundle->ohos_native_window_ = window;

  ON_CALL(*adapter_, SetOutputSurface(_))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_OK));

  auto result = wrapper_->SetSurface(surface_bundle);
  EXPECT_TRUE(result);
}

TEST_F(CodecWrapperTest, SetSurface_AfterCodecMoved) {
  auto pair = wrapper_->TakeCodecSurfacePair();
  ASSERT_TRUE(pair.first != nullptr);

  auto surface_bundle = base::MakeRefCounted<CodecSurfaceBundle>();
  auto result = wrapper_->SetSurface(surface_bundle);
  EXPECT_FALSE(result);
}

TEST_F(CodecWrapperTest, CodecOutputBuffer_CallbackInvocation) {
  // Use the existing wrapper_ from the test fixture which already has
  // output_buffer_release_cb_ as a mock callback
  EXPECT_CALL(output_buffer_release_cb_, Run(_)).Times(0);

  auto eos = DecoderBuffer::CreateEOSBuffer();
  wrapper_->QueueInputBuffer(*eos);

  base::TimeDelta presentation_time;
  bool end_of_stream = false;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  wrapper_->DequeueOutputBuffer(&presentation_time, &end_of_stream,
                                &codec_buffer);

  EXPECT_TRUE(end_of_stream);
  // For EOS, no CodecOutputBuffer is created, so callback won't be called
}

TEST_F(CodecWrapperTest, DiscardOutputBuffers_MultipleCalls) {
  wrapper_->DiscardOutputBuffers();
  wrapper_->DiscardOutputBuffers();
  wrapper_->DiscardOutputBuffers();

  EXPECT_FALSE(wrapper_->HasUnreleasedOutputBuffers());
}

TEST_F(CodecWrapperTest, SetDecryptionConfig_DifferentParameters) {
  void* session = nullptr;
  bool isSecure = true;
  EXPECT_CALL(*adapter_, SetDecryptionConfig(session, isSecure))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  auto result1 = wrapper_->SetDecryptionConfig(session, isSecure);
  EXPECT_TRUE(result1);

  bool isSecure2 = false;
  EXPECT_CALL(*adapter_, SetDecryptionConfig(session, isSecure2))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  auto result2 = wrapper_->SetDecryptionConfig(session, isSecure2);
  EXPECT_TRUE(result2);
}

TEST_F(CodecWrapperTest, SurfaceBundle_Get) {
  auto surface_bundle = wrapper_->SurfaceBundle();
  EXPECT_NE(surface_bundle, nullptr);
}

#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
TEST_F(CodecWrapperTest, SetVideoSurface_WidgetIdPositive) {
  int32_t widget_id = 123;
  ASSERT_NO_FATAL_FAILURE(wrapper_->SetVideoSurface(widget_id, false));
}

TEST_F(CodecWrapperTest, SetVideoSurface_WidgetIdNegative) {
  int32_t widget_id = -1;
  ASSERT_NO_FATAL_FAILURE(wrapper_->SetVideoSurface(widget_id, false));
}

TEST_F(CodecWrapperTest, SetVideoSurface_SurfacePending) {
  int32_t widget_id = 123;
  bool is_surface_pending = true;
  ASSERT_NO_FATAL_FAILURE(
      wrapper_->SetVideoSurface(widget_id, is_surface_pending));
}
#endif  // ARKWEB_VIDEO_ASSISTANT

#if BUILDFLAG(ARKWEB_MEDIA_DMABUF)
TEST_F(CodecWrapperTest, RecycleDmaBuffer_Success) {
  ASSERT_NO_FATAL_FAILURE(wrapper_->RecycleDmaBuffer());
}

TEST_F(CodecWrapperTest, RecycleDmaBuffer_MultipleCalls) {
  ASSERT_NO_FATAL_FAILURE(wrapper_->RecycleDmaBuffer());
  ASSERT_NO_FATAL_FAILURE(wrapper_->RecycleDmaBuffer());
  ASSERT_NO_FATAL_FAILURE(wrapper_->RecycleDmaBuffer());
}

TEST_F(CodecWrapperTest, ResumeDmaBuffer_Success) {
  ASSERT_NO_FATAL_FAILURE(wrapper_->ResumeDmaBuffer());
}

TEST_F(CodecWrapperTest, ResumeDmaBuffer_MultipleCalls) {
  ASSERT_NO_FATAL_FAILURE(wrapper_->ResumeDmaBuffer());
  ASSERT_NO_FATAL_FAILURE(wrapper_->ResumeDmaBuffer());
  ASSERT_NO_FATAL_FAILURE(wrapper_->ResumeDmaBuffer());
}

TEST_F(CodecWrapperTest, RecycleDmaBuffer_AfterTakeCodec) {
  auto pair = wrapper_->TakeCodecSurfacePair();
  ASSERT_TRUE(pair.first != nullptr);

  ASSERT_NO_FATAL_FAILURE(wrapper_->RecycleDmaBuffer());
}

TEST_F(CodecWrapperTest, ResumeDmaBuffer_AfterTakeCodec) {
  auto pair = wrapper_->TakeCodecSurfacePair();
  ASSERT_TRUE(pair.first != nullptr);

  ASSERT_NO_FATAL_FAILURE(wrapper_->ResumeDmaBuffer());
}
#endif  // ARKWEB_MEDIA_DMABUF

// ==================== Uncovered branch tests ====================

// ---------- SetSurface: DECODER_ERROR branch ----------
TEST_F(CodecWrapperTest, SetSurface_DecoderError) {
  int32_t value = 1;
  intptr_t int_as_ptr = reinterpret_cast<intptr_t>(&value);
  void* window = reinterpret_cast<void*>(int_as_ptr);
  auto surface_bundle = base::MakeRefCounted<CodecSurfaceBundle>();
  surface_bundle->ohos_native_window_ = window;

  ON_CALL(*adapter_, SetOutputSurface(_))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_ERROR));

  auto result = wrapper_->SetSurface(surface_bundle);
  EXPECT_FALSE(result);
}

// ---------- SetDecryptionConfig: non-DECODER_OK branch ----------
TEST_F(CodecWrapperTest, SetDecryptionConfig_DecoderError) {
  void* session = nullptr;
  bool isSecure = true;
  EXPECT_CALL(*adapter_, SetDecryptionConfig(session, isSecure))
      .WillOnce(Return(DecoderAdapterCode::DECODER_ERROR));
  auto result = wrapper_->SetDecryptionConfig(session, isSecure);
  EXPECT_FALSE(result);
}

// ---------- CodecOutputBuffer: null codec branches ----------
#if BUILDFLAG(ARKWEB_UNITTESTS)
TEST_F(CodecWrapperTest, CodecOutputBuffer_ReleaseToSurface_NullCodec) {
  auto buffer =
      CodecOutputBuffer::CreateForTesting(gfx::Size(640, 480),
#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
      false,
#endif
      gfx::ColorSpace::CreateSRGB());
  EXPECT_TRUE(buffer->ReleaseToSurface());
}

TEST_F(CodecWrapperTest, CodecOutputBuffer_Destructor_Unrendered_NullCodec) {
  {
    auto buffer =
        CodecOutputBuffer::CreateForTesting(gfx::Size(320, 240),
#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
      false,
#endif
      gfx::ColorSpace::CreateSRGB());
    // Don't call ReleaseToSurface; destructor with !was_rendered_ && !codec_
  }
}

TEST_F(CodecWrapperTest, CodecOutputBuffer_SizeAndColorSpace) {
  gfx::Size expected_size(1280, 720);
  gfx::ColorSpace expected_cs = gfx::ColorSpace::CreateSRGB();
  auto buffer = CodecOutputBuffer::CreateForTesting(expected_size,
#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
        false,
#endif
        expected_cs);
  EXPECT_EQ(buffer->size(), expected_size);
  EXPECT_EQ(buffer->color_space(), expected_cs);
}

#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
TEST_F(CodecWrapperTest, CodecOutputBuffer_RenderVideoView_True) {
  auto buffer = CodecOutputBuffer::CreateForTesting(
      gfx::Size(640, 480), true, gfx::ColorSpace::CreateSRGB());
  EXPECT_TRUE(buffer->RenderVideoView());
}

TEST_F(CodecWrapperTest, CodecOutputBuffer_RenderVideoView_False) {
  auto buffer = CodecOutputBuffer::CreateForTesting(
      gfx::Size(640, 480), false, gfx::ColorSpace::CreateSRGB());
  EXPECT_FALSE(buffer->RenderVideoView());
}
#endif  // ARKWEB_VIDEO_ASSISTANT
#endif  // ARKWEB_UNITTESTS

// ---------- QueueInputBuffer: normal buffer branches ----------
TEST_F(CodecWrapperTest, QueueInputBuffer_NormalBuffer_DecoderOK) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  auto status = wrapper_->QueueInputBuffer(*fake_decoder_buffer_);
  EXPECT_EQ(status, CodecWrapper::QueueStatus::kOk);
}

TEST_F(CodecWrapperTest, QueueInputBuffer_NormalBuffer_DecoderError) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_ERROR));
  auto status = wrapper_->QueueInputBuffer(*fake_decoder_buffer_);
  EXPECT_EQ(status, CodecWrapper::QueueStatus::kError);
}

TEST_F(CodecWrapperTest, QueueInputBuffer_NormalBuffer_TryAgainLater) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_RETRY));
  auto status = wrapper_->QueueInputBuffer(*fake_decoder_buffer_);
  EXPECT_EQ(status, CodecWrapper::QueueStatus::kTryAgainLater);
}

// ---------- QueueInputBuffer: EOS from running state (non-elided) ----------
TEST_F(CodecWrapperTest, QueueInputBuffer_EOS_FromRunningState) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  wrapper_->QueueInputBuffer(*fake_decoder_buffer_);

  // Now in kRunning state; queue EOS (non-elided path, calls QueueInputBufferEOS)
  PushInputBuffer(1);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  auto eos = DecoderBuffer::CreateEOSBuffer();
  auto status = wrapper_->QueueInputBuffer(*eos);
  EXPECT_EQ(status, CodecWrapper::QueueStatus::kOk);
  EXPECT_TRUE(wrapper_->IsDraining());
}

TEST_F(CodecWrapperTest, QueueInputBuffer_EOS_FromRunningState_TryAgainLater) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  wrapper_->QueueInputBuffer(*fake_decoder_buffer_);

  // Queue EOS with DECODER_RETRY (no input buffer available for EOS)
  auto eos = DecoderBuffer::CreateEOSBuffer();
  auto status = wrapper_->QueueInputBuffer(*eos);
  EXPECT_EQ(status, CodecWrapper::QueueStatus::kTryAgainLater);
}

// ---------- DequeueOutputBuffer: output buffer branches ----------
TEST_F(CodecWrapperTest, DequeueOutputBuffer_WithOutputBuffer) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  wrapper_->QueueInputBuffer(*fake_decoder_buffer_);

  // Bridge reads signal_->outputQueue_ directly
  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  ON_CALL(*adapter_, GetOutputFormatDec(_))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_OK));
  ON_CALL(*adapter_, ReleaseOutputBufferDec(_, _))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_OK));

  base::TimeDelta presentation_time;
  bool end_of_stream = false;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  auto status = wrapper_->DequeueOutputBuffer(&presentation_time,
                                              &end_of_stream, &codec_buffer);
  EXPECT_EQ(status, CodecWrapper::DequeueStatus::kOk);
  EXPECT_FALSE(end_of_stream);
  EXPECT_NE(codec_buffer, nullptr);
  EXPECT_TRUE(wrapper_->HasUnreleasedOutputBuffers());
}

TEST_F(CodecWrapperTest, DequeueOutputBuffer_WithEOSOutputFromCodec) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  wrapper_->QueueInputBuffer(*fake_decoder_buffer_);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_EOS, 1000);
  ON_CALL(*adapter_, ReleaseOutputBufferDec(_, _))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_OK));

  base::TimeDelta presentation_time;
  bool end_of_stream = false;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  auto status = wrapper_->DequeueOutputBuffer(&presentation_time,
                                              &end_of_stream, &codec_buffer);
  EXPECT_EQ(status, CodecWrapper::DequeueStatus::kOk);
  EXPECT_TRUE(end_of_stream);
  EXPECT_TRUE(wrapper_->IsDrained());
}

TEST_F(CodecWrapperTest, DequeueOutputBuffer_GetOutputFormatError) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  wrapper_->QueueInputBuffer(*fake_decoder_buffer_);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  // GetOutputFormat fails → wrapper falls back to config size (640x480)
  ON_CALL(*adapter_, GetOutputFormatDec(_))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_ERROR));
  ON_CALL(*adapter_, ReleaseOutputBufferDec(_, _))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_OK));

  base::TimeDelta presentation_time;
  bool end_of_stream = false;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  auto status = wrapper_->DequeueOutputBuffer(&presentation_time,
                                              &end_of_stream, &codec_buffer);
  EXPECT_EQ(status, CodecWrapper::DequeueStatus::kOk);
  EXPECT_NE(codec_buffer, nullptr);
  EXPECT_EQ(codec_buffer->size(), gfx::Size(640, 480));
}

// ---------- ReleaseCodecOutputBuffer via CodecOutputBuffer lifecycle ----------
TEST_F(CodecWrapperTest, ReleaseCodecOutputBuffer_ReleaseToSurface) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  wrapper_->QueueInputBuffer(*fake_decoder_buffer_);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  ON_CALL(*adapter_, GetOutputFormatDec(_))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_OK));
  ON_CALL(*adapter_, ReleaseOutputBufferDec(_, _))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_OK));

  auto codec_buffer = DequeueCodecOutputBuffer();
  ASSERT_NE(codec_buffer, nullptr);
  // While the dequeued buffer is alive it is tracked as unreleased.
  EXPECT_TRUE(wrapper_->HasUnreleasedOutputBuffers());
  EXPECT_TRUE(codec_buffer->ReleaseToSurface());
  EXPECT_FALSE(wrapper_->HasUnreleasedOutputBuffers());
}

TEST_F(CodecWrapperTest, ReleaseCodecOutputBuffer_DestructorUnrendered) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  wrapper_->QueueInputBuffer(*fake_decoder_buffer_);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  ON_CALL(*adapter_, GetOutputFormatDec(_))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_OK));
  ON_CALL(*adapter_, ReleaseOutputBufferDec(_, _))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_OK));

  {
    auto codec_buffer = DequeueCodecOutputBuffer();
    // Destructor calls ReleaseCodecOutputBuffer(id_, false)
  }
  EXPECT_FALSE(wrapper_->HasUnreleasedOutputBuffers());
}

// ---------- State transition tests ----------
TEST_F(CodecWrapperTest, IsDraining_AfterEOSQueue) {
  auto eos = DecoderBuffer::CreateEOSBuffer();
  wrapper_->QueueInputBuffer(*eos);
  EXPECT_TRUE(wrapper_->IsDraining());
  EXPECT_FALSE(wrapper_->IsDrained());
  EXPECT_FALSE(wrapper_->IsFlushed());
}

TEST_F(CodecWrapperTest, IsDrained_AfterEOSDequeue) {
  auto eos = DecoderBuffer::CreateEOSBuffer();
  wrapper_->QueueInputBuffer(*eos);

  base::TimeDelta presentation_time;
  bool end_of_stream = false;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  wrapper_->DequeueOutputBuffer(&presentation_time, &end_of_stream,
                                &codec_buffer);

  EXPECT_TRUE(wrapper_->IsDrained());
  EXPECT_FALSE(wrapper_->IsDraining());
}

TEST_F(CodecWrapperTest, Flush_WhenAlreadyFlushed) {
  EXPECT_TRUE(wrapper_->IsFlushed());
  EXPECT_CALL(*adapter_, FlushDecoder())
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_CALL(*adapter_, StartDecoder())
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_TRUE(wrapper_->Flush());
  EXPECT_TRUE(wrapper_->IsFlushed());
}

TEST_F(CodecWrapperTest, Flush_AfterDraining) {
  auto eos = DecoderBuffer::CreateEOSBuffer();
  wrapper_->QueueInputBuffer(*eos);
  EXPECT_TRUE(wrapper_->IsDraining());

  EXPECT_CALL(*adapter_, FlushDecoder())
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_CALL(*adapter_, StartDecoder())
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_TRUE(wrapper_->Flush());
  EXPECT_TRUE(wrapper_->IsFlushed());
}

// ---------- ARKWEB_VIDEO_ASSISTANT uncovered branches ----------
#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
TEST_F(CodecWrapperTest, SetPreciseSeekTarget) {
  int64_t target = 5000000;
  ASSERT_NO_FATAL_FAILURE(wrapper_->SetPreciseSeekTarget(target));
}

TEST_F(CodecWrapperTest, SetVideoSurface_NotPending_PositiveWidgetId) {
  int32_t widget_id = 100;
  ASSERT_NO_FATAL_FAILURE(wrapper_->SetVideoSurface(widget_id, false));
}

TEST_F(CodecWrapperTest, SetVideoSurface_NotPending_ZeroWidgetId) {
  int32_t widget_id = 0;
  ASSERT_NO_FATAL_FAILURE(wrapper_->SetVideoSurface(widget_id, false));
}

TEST_F(CodecWrapperTest, SetVideoSurface_Pending_ThenNotPending) {
  wrapper_->SetVideoSurface(123, true);
  ASSERT_NO_FATAL_FAILURE(wrapper_->SetVideoSurface(456, false));
}

TEST_F(CodecWrapperTest, OnBufferRendered_ThroughCodecOutputBuffer) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  wrapper_->QueueInputBuffer(*fake_decoder_buffer_);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  ON_CALL(*adapter_, GetOutputFormatDec(_))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_OK));
  ON_CALL(*adapter_, ReleaseOutputBufferDec(_, _))
      .WillByDefault(Return(DecoderAdapterCode::DECODER_OK));
}
#endif  // ARKWEB_VIDEO_ASSISTANT

// ==================== Additional uncovered branch tests ====================

// ---------- ReleaseCodecOutputBuffer: invalid id (not in buffer_ids_)
// ---------- Access impl_ directly to test ReleaseCodecOutputBuffer with an id
// that doesn't exist in buffer_ids_. Since no buffer has been dequeued,
// buffer_ids_ is empty and any id is invalid.
TEST_F(CodecWrapperTest, ReleaseCodecOutputBuffer_InvalidId) {
  // Call ReleaseCodecOutputBuffer with a bogus id. buffer_ids_ is empty,
  // so the id won't be found and the function returns false.
  bool result = wrapper_->impl_->ReleaseCodecOutputBuffer(999, true);
  EXPECT_FALSE(result);
}

// ---------- DequeueOutputBuffer: empty output queue → kTryAgainLater
// ---------- With an empty output queue, the bridge's DequeueOutputBuffer
// returns DECODER_RETRY, and the wrapper immediately returns kTryAgainLater.
TEST_F(CodecWrapperTest, DequeueOutputBuffer_EmptyQueue_TryAgainLater) {
  base::TimeDelta presentation_time;
  bool end_of_stream = false;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;

  // With empty outputQueue_, bridge returns DECODER_RETRY, wrapper returns
  // kTryAgainLater on the first attempt.
  auto status = wrapper_->DequeueOutputBuffer(&presentation_time,
                                              &end_of_stream, &codec_buffer);
  EXPECT_EQ(status, CodecWrapper::DequeueStatus::kTryAgainLater);
}

// ---------- CodecWrapper::SetSurface with null impl_ ----------
#if BUILDFLAG(ARKWEB_TEST)
TEST_F(CodecWrapperTest, SetSurface_NullImpl) {
  wrapper_->impl_ = nullptr;
  auto result =
      wrapper_->SetSurface(base::MakeRefCounted<CodecSurfaceBundle>());
  EXPECT_FALSE(result);
}
#endif  // ARKWEB_TEST

#if BUILDFLAG(ARKWEB_MEDIA_DMABUF)
// ---------- RecycleDmaBuffer / ResumeDmaBuffer with null impl_ ----------
#if BUILDFLAG(ARKWEB_TEST)
TEST_F(CodecWrapperTest, RecycleDmaBuffer_NullImpl) {
  wrapper_->impl_ = nullptr;
  ASSERT_NO_FATAL_FAILURE(wrapper_->RecycleDmaBuffer());
}

TEST_F(CodecWrapperTest, ResumeDmaBuffer_NullImpl) {
  wrapper_->impl_ = nullptr;
  ASSERT_NO_FATAL_FAILURE(wrapper_->ResumeDmaBuffer());
}
#endif  // ARKWEB_TEST
#endif  // ARKWEB_MEDIA_DMABUF

// ==================== Round-3 uncovered branch tests ====================

// ---------- ReleaseCodecOutputBuffer: post to non-current release runner
// ----------
TEST_F(CodecWrapperTest, ReleaseCodecOutputBuffer_PostTaskToReleaseRunner) {
  base::Thread release_thread("release_thread");
  ASSERT_TRUE(release_thread.Start());
  auto harness = MakeWrapper(release_thread.task_runner(),
                             output_buffer_release_cb_.Get());

  PushInputBufferTo(harness.signal, 0);
  EXPECT_CALL(*harness.adapter, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(harness.wrapper->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);

  PushOutputBufferTo(harness.signal, 0, BufferFlag::CODEC_BUFFER_FLAG_NONE,
                     1000);
  {
    auto codec_buffer = DequeueCodecOutputBufferFrom(harness.wrapper.get());
    EXPECT_NE(codec_buffer, nullptr);
    EXPECT_TRUE(harness.wrapper->HasUnreleasedOutputBuffers());
    // Destructor releases with render=false; the release runs on
    // release_thread, not on the current sequence.
  }
  // The release task has been posted but may not have run yet.
  release_thread.FlushForTesting();
  EXPECT_FALSE(harness.wrapper->HasUnreleasedOutputBuffers());
}

// ---------- ReleaseCodecOutputBuffer: null release task runner ----------
TEST_F(CodecWrapperTest, ReleaseCodecOutputBuffer_NullReleaseRunner) {
  auto harness = MakeWrapper(nullptr, output_buffer_release_cb_.Get());

  PushInputBufferTo(harness.signal, 0);
  EXPECT_CALL(*harness.adapter, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(harness.wrapper->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);

  PushOutputBufferTo(harness.signal, 0, BufferFlag::CODEC_BUFFER_FLAG_NONE,
                     1000);
  {
    auto codec_buffer = DequeueCodecOutputBufferFrom(harness.wrapper.get());
    EXPECT_NE(codec_buffer, nullptr);
    EXPECT_CALL(output_buffer_release_cb_, Run(true));
    // Destructor releases inline because release_task_runner_ is null.
  }
  task_environment_.RunUntilIdle();
  EXPECT_FALSE(harness.wrapper->HasUnreleasedOutputBuffers());
}

// ---------- ReleaseCodecOutputBuffer: null output release callback ----------
TEST_F(CodecWrapperTest, ReleaseCodecOutputBuffer_NullCallback) {
  auto harness = MakeWrapper(task_runner_, CodecWrapper::OutputReleasedCB());

  PushInputBufferTo(harness.signal, 0);
  EXPECT_CALL(*harness.adapter, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(harness.wrapper->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);

  PushOutputBufferTo(harness.signal, 0, BufferFlag::CODEC_BUFFER_FLAG_NONE,
                     1000);
  {
    auto codec_buffer = DequeueCodecOutputBufferFrom(harness.wrapper.get());
    EXPECT_NE(codec_buffer, nullptr);
    // Destructor releases; output_buffer_release_cb_ is null, must not crash.
  }
  task_environment_.RunUntilIdle();
  EXPECT_FALSE(harness.wrapper->HasUnreleasedOutputBuffers());
}

// ---------- ReleaseCodecOutputBuffer: codec moved out (null codec_) ----------
TEST_F(CodecWrapperTest, ReleaseCodecOutputBuffer_AfterTakeCodecSurfacePair) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(wrapper_->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  auto codec_buffer = DequeueCodecOutputBuffer();
  EXPECT_NE(codec_buffer, nullptr);

  auto pair = wrapper_->TakeCodecSurfacePair();
  ASSERT_TRUE(pair.first != nullptr);

  // codec_ inside the impl is null now; render=true skips the post path.
  EXPECT_FALSE(codec_buffer->ReleaseToSurface());
  EXPECT_FALSE(wrapper_->HasUnreleasedOutputBuffers());
}

// ---------- ReleaseCodecOutputBuffer: decoder in error state ----------
TEST_F(CodecWrapperTest, ReleaseCodecOutputBuffer_InErrorState) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(wrapper_->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  auto codec_buffer = DequeueCodecOutputBuffer();
  EXPECT_NE(codec_buffer, nullptr);

  // Send a normal buffer that fails, moving the wrapper into kError.
  PushInputBuffer(1);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_ERROR));
  EXPECT_EQ(wrapper_->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kError);

  EXPECT_FALSE(codec_buffer->ReleaseToSurface());
}

// ---------- DiscardOutputBuffers with an outstanding buffer ----------
TEST_F(CodecWrapperTest, DiscardOutputBuffers_WithOutstandingBuffer) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(wrapper_->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  auto codec_buffer = DequeueCodecOutputBuffer();
  EXPECT_NE(codec_buffer, nullptr);
  EXPECT_TRUE(wrapper_->HasUnreleasedOutputBuffers());

  EXPECT_CALL(*adapter_, ReleaseOutputBufferDec(0, false));
  wrapper_->DiscardOutputBuffers();
  EXPECT_FALSE(wrapper_->HasUnreleasedOutputBuffers());
  // The id was discarded from buffer_ids_, so the release is rejected.
  EXPECT_FALSE(codec_buffer->ReleaseToSurface());
}

// ---------- TakeCodecSurfacePair with an outstanding buffer ----------
TEST_F(CodecWrapperTest, TakeCodecSurfacePair_WithOutstandingBuffer) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(wrapper_->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  auto codec_buffer = DequeueCodecOutputBuffer();
  EXPECT_NE(codec_buffer, nullptr);

  EXPECT_CALL(*adapter_, ReleaseOutputBufferDec(0, false));
  auto pair = wrapper_->TakeCodecSurfacePair();
  ASSERT_TRUE(pair.first != nullptr);
  EXPECT_FALSE(wrapper_->HasUnreleasedOutputBuffers());
}

// ---------- DequeueOutputBuffer: elided EOS with null end_of_stream ----------
TEST_F(CodecWrapperTest, DequeueOutputBuffer_ElidedEos_NullEosArg) {
  auto eos = DecoderBuffer::CreateEOSBuffer();
  EXPECT_EQ(wrapper_->QueueInputBuffer(*eos), CodecWrapper::QueueStatus::kOk);
  EXPECT_TRUE(wrapper_->IsDraining());

  base::TimeDelta presentation_time;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  auto status =
      wrapper_->DequeueOutputBuffer(&presentation_time, nullptr, &codec_buffer);
  EXPECT_EQ(status, CodecWrapper::DequeueStatus::kOk);
  EXPECT_TRUE(wrapper_->IsDrained());
}

// ---------- DequeueOutputBuffer: codec EOS with null end_of_stream ----------
TEST_F(CodecWrapperTest, DequeueOutputBuffer_CodecEos_NullEosArg) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(wrapper_->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_EOS, 1000);
  base::TimeDelta presentation_time;
  std::unique_ptr<CodecOutputBuffer> codec_buffer;
  auto status =
      wrapper_->DequeueOutputBuffer(&presentation_time, nullptr, &codec_buffer);
  EXPECT_EQ(status, CodecWrapper::DequeueStatus::kOk);
  EXPECT_TRUE(wrapper_->IsDrained());
}

// ---------- QueueInputBuffer: EOS queued while already draining ----------
TEST_F(CodecWrapperTest, QueueInputBuffer_EosTwice_FromDrainingState) {
  auto eos1 = DecoderBuffer::CreateEOSBuffer();
  EXPECT_EQ(wrapper_->QueueInputBuffer(*eos1), CodecWrapper::QueueStatus::kOk);
  EXPECT_TRUE(wrapper_->IsDraining());

  // Second EOS goes through the real QueueInputBufferEOS bridge path.
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(0, 0, 0, 0,
                                             BufferFlag::CODEC_BUFFER_FLAG_EOS))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  auto eos2 = DecoderBuffer::CreateEOSBuffer();
  EXPECT_EQ(wrapper_->QueueInputBuffer(*eos2), CodecWrapper::QueueStatus::kOk);
  EXPECT_TRUE(wrapper_->IsDraining());
}

#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
// ---------- PreciseSeek: buffer id not found ----------
TEST_F(CodecWrapperTest, PreciseSeek_BufferIdNotFound) {
  // No buffer has been dequeued, so the map is empty.
  EXPECT_FALSE(wrapper_->impl_->PreciseSeek(999));
}

// ---------- ReleaseCodecOutputBuffer: precise seek hit keeps render ----------
TEST_F(CodecWrapperTest, ReleaseCodecOutputBuffer_PreciseSeekHit) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(wrapper_->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  auto codec_buffer = DequeueCodecOutputBuffer();
  EXPECT_NE(codec_buffer, nullptr);

  // Buffer timestamp (1000us) is past the target (500us): render with
  // render=true is passed down to the codec.
  wrapper_->SetPreciseSeekTarget(500);
  EXPECT_CALL(*adapter_, ReleaseOutputBufferDec(0, true));
  EXPECT_TRUE(codec_buffer->ReleaseToSurface());
  EXPECT_FALSE(wrapper_->HasUnreleasedOutputBuffers());
}

// ---------- ReleaseCodecOutputBuffer: precise seek miss drops render
// ----------
TEST_F(CodecWrapperTest, ReleaseCodecOutputBuffer_PreciseSeekMiss) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(wrapper_->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  auto codec_buffer = DequeueCodecOutputBuffer();
  EXPECT_NE(codec_buffer, nullptr);

  // Buffer timestamp (1000us) is before the target (2000us): PreciseSeek
  // returns false and the buffer is released without rendering.
  wrapper_->SetPreciseSeekTarget(2000);
  EXPECT_CALL(*adapter_, ReleaseOutputBufferDec(0, false));
  EXPECT_TRUE(codec_buffer->ReleaseToSurface());
  EXPECT_FALSE(wrapper_->HasUnreleasedOutputBuffers());
}

// ---------- OnBufferRendered: not pending is a no-op ----------
TEST_F(CodecWrapperTest, OnBufferRendered_NotPending) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(wrapper_->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  auto codec_buffer = DequeueCodecOutputBuffer();
  EXPECT_NE(codec_buffer, nullptr);

  ASSERT_NO_FATAL_FAILURE(codec_buffer->OnBufferRendered());
  EXPECT_FALSE(wrapper_->impl_->is_surface_pending_);
}

// ---------- OnBufferRendered: pending + rendered triggers surface switch ----
TEST_F(CodecWrapperTest, OnBufferRendered_PendingAndRendered) {
  // Queue a pending surface with id -1; bridge SetVideoSurface(-1) matches
  // its current video_surface_id_ (-1) and returns OK without touching the
  // native window tracker.
  wrapper_->SetVideoSurface(-1, true);
  EXPECT_TRUE(wrapper_->impl_->is_surface_pending_);

  wrapper_->impl_->did_last_outputbuffer_rendered_ = true;
  wrapper_->impl_->OnBufferRendered();
  EXPECT_FALSE(wrapper_->impl_->is_surface_pending_);
  EXPECT_EQ(wrapper_->impl_->pending_surface_id_, -1);
}

// ---------- OnBufferRendered: pending but not yet rendered ----------
TEST_F(CodecWrapperTest, OnBufferRendered_PendingNotRendered) {
  wrapper_->SetVideoSurface(-1, true);
  EXPECT_TRUE(wrapper_->impl_->is_surface_pending_);

  wrapper_->impl_->OnBufferRendered();
  // Still pending because the last output buffer has not rendered yet.
  EXPECT_TRUE(wrapper_->impl_->is_surface_pending_);
}

// ---------- OnBufferRendered after codec moved out ----------
TEST_F(CodecWrapperTest, OnBufferRendered_PendingAfterTakeCodecSurfacePair) {
  wrapper_->SetVideoSurface(-1, true);
  auto pair = wrapper_->TakeCodecSurfacePair();
  ASSERT_TRUE(pair.first != nullptr);

  wrapper_->impl_->did_last_outputbuffer_rendered_ = true;
  // codec_ is null inside the impl; PendingSetVideoSurface must be skipped.
  ASSERT_NO_FATAL_FAILURE(wrapper_->impl_->OnBufferRendered());
}

// ---------- SetVideoSurface: codec moved out ----------
TEST_F(CodecWrapperTest, SetVideoSurface_AfterTakeCodecSurfacePair) {
  auto pair = wrapper_->TakeCodecSurfacePair();
  ASSERT_TRUE(pair.first != nullptr);

  ASSERT_NO_FATAL_FAILURE(wrapper_->SetVideoSurface(5, false));
  EXPECT_FALSE(wrapper_->impl_->is_surface_pending_);
}

// ---------- CodecOutputBuffer::OnBufferRendered with null codec (test ctor) --
TEST_F(CodecWrapperTest, CodecOutputBuffer_OnBufferRendered_NullCodec) {
  auto buffer = CodecOutputBuffer::CreateForTesting(
      gfx::Size(640, 480), false, gfx::ColorSpace::CreateSRGB());
  ASSERT_NO_FATAL_FAILURE(buffer->OnBufferRendered());
}

// ---------- ReleaseToSurface after precise seek already resolved ----------
TEST_F(CodecWrapperTest, ReleaseCodecOutputBuffer_PreciseSeekTargetReset) {
  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(wrapper_->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);

  PushOutputBuffer(0, BufferFlag::CODEC_BUFFER_FLAG_NONE, 1000);
  auto codec_buffer = DequeueCodecOutputBuffer();
  EXPECT_NE(codec_buffer, nullptr);

  // After a hit the target resets to -1, so the next render path skips
  // PreciseSeek entirely.
  wrapper_->SetPreciseSeekTarget(500);
  EXPECT_CALL(*adapter_, ReleaseOutputBufferDec(0, true));
  EXPECT_TRUE(codec_buffer->ReleaseToSurface());

  PushInputBuffer(0);
  EXPECT_CALL(*adapter_, QueueInputBufferDec(_, _, _, _, _))
      .WillOnce(Return(DecoderAdapterCode::DECODER_OK));
  EXPECT_EQ(wrapper_->QueueInputBuffer(*fake_decoder_buffer_),
            CodecWrapper::QueueStatus::kOk);
  PushOutputBuffer(1, BufferFlag::CODEC_BUFFER_FLAG_NONE, 2000);
  auto codec_buffer2 = DequeueCodecOutputBuffer();
  EXPECT_NE(codec_buffer2, nullptr);
  EXPECT_CALL(*adapter_, ReleaseOutputBufferDec(1, true));
  EXPECT_TRUE(codec_buffer2->ReleaseToSurface());
}
#endif  // ARKWEB_VIDEO_ASSISTANT

}  // namespace media
