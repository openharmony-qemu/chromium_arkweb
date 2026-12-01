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

#include "content/browser/devtools/protocol/io_handler.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

#include "base/test/task_environment.h"
#include "content/browser/devtools/devtools_io_context.h"
#include "content/browser/devtools/protocol/io.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/inspector_protocol/crdtp/dispatch.h"

namespace content::protocol {

namespace {

// A Stream subclass that serves a fixed in-memory payload so tests can drive
// IOHandler::Read/Close without a real file or blob stream.
class TestStream : public DevToolsIOContext::Stream {
 public:
  explicit TestStream(scoped_refptr<base::SequencedTaskRunner> task_runner,
                      std::string data,
                      bool supports_seek = true)
      : DevToolsIOContext::Stream(std::move(task_runner)),
        data_(std::move(data)),
        supports_seek_(supports_seek) {}

  bool SupportsSeek() const override { return supports_seek_; }

  // Exposes the protected Stream::Register to tests.
  std::string Register(DevToolsIOContext* context) {
    return DevToolsIOContext::Stream::Register(context);
  }

  void Read(off_t position, size_t max_size, ReadCallback callback) override {
    size_t start = position < 0 ? 0 : static_cast<size_t>(position);
    if (start >= data_.size()) {
      std::move(callback).Run(std::make_unique<std::string>(),
                              /*base64_encoded=*/false, StatusEOF);
      return;
    }
    size_t len = std::min(max_size, data_.size() - start);
    auto chunk = std::make_unique<std::string>(data_.substr(start, len));
    bool eof = (start + len) >= data_.size();
    std::move(callback).Run(std::move(chunk), /*base64_encoded=*/false,
                            eof ? StatusEOF : StatusSuccess);
  }

 private:
  std::string data_;
  bool supports_seek_;
};

// A ReadCallback stub that captures the sendSuccess/sendFailure results into
// an externally-owned Result so tests can assert on them after the callback
// has been invoked and destroyed by the handler. The in-memory TestStream
// invokes the callback synchronously inside IOHandler::Read, which destroys
// it before Read() returns; a raw pointer to the callback itself would dangle
// (use-after-free), so results live in a test-owned object instead.
class TestReadCallback : public IO::Backend::ReadCallback {
 public:
  struct Result {
    bool success_called = false;
    bool failure_called = false;
    bool fall_through_called = false;
    std::optional<bool> base64_encoded;
    std::string data;
    bool eof = false;
    DispatchResponse response = DispatchResponse::Success();
  };

  explicit TestReadCallback(Result* result) : result_(result) {}

  void sendSuccess(std::optional<bool> base64_encoded,
                   const std::string& data,
                   bool eof) override {
    result_->success_called = true;
    result_->base64_encoded = base64_encoded;
    result_->data = data;
    result_->eof = eof;
  }

  void sendFailure(const DispatchResponse& response) override {
    result_->failure_called = true;
    result_->response = response;
  }

  void fallThrough() override { result_->fall_through_called = true; }

 private:
  Result* result_;
};

}  // namespace

class IOHandlerTest : public testing::Test {
 public:
  IOHandlerTest()
      : io_context_(std::make_unique<DevToolsIOContext>()),
        handler_(io_context_.get()) {}

 protected:
  base::test::TaskEnvironment task_environment_;
  std::unique_ptr<DevToolsIOContext> io_context_;
  IOHandler handler_;
};

TEST_F(IOHandlerTest, ReadUnknownHandleReturnsInvalidStreamHandleError) {
  TestReadCallback::Result result;
  handler_.Read("no-such-handle", std::nullopt, 1024,
                std::make_unique<TestReadCallback>(&result));
  EXPECT_TRUE(result.failure_called);
  EXPECT_FALSE(result.success_called);
  EXPECT_EQ(crdtp::DispatchCode::INVALID_PARAMS, result.response.Code());
  EXPECT_EQ("Invalid stream handle", result.response.Message());
}

TEST_F(IOHandlerTest, ReadZeroSizeReturnsInvalidMaxReadSizeError) {
  auto stream = base::MakeRefCounted<TestStream>(
      task_environment_.GetMainThreadTaskRunner(), "hello world");
  const std::string handle = stream->Register(io_context_.get());

  TestReadCallback::Result result;
  handler_.Read(handle, std::nullopt, 0,
                std::make_unique<TestReadCallback>(&result));

  EXPECT_TRUE(result.failure_called);
  EXPECT_FALSE(result.success_called);
  EXPECT_EQ(crdtp::DispatchCode::INVALID_PARAMS, result.response.Code());
  EXPECT_EQ("Invalid max read size", result.response.Message());
  // A rejected Read must not consume the stream: the handle stays registered.
  EXPECT_TRUE(io_context_->GetByHandle(handle));
}

TEST_F(IOHandlerTest, ReadWithOffsetOnNonSeekableStreamFails) {
  auto stream = base::MakeRefCounted<TestStream>(
      task_environment_.GetMainThreadTaskRunner(), "hello world",
      /*supports_seek=*/false);
  const std::string handle = stream->Register(io_context_.get());

  TestReadCallback::Result result;
  handler_.Read(handle, /*offset=*/5, /*size=*/1024,
                std::make_unique<TestReadCallback>(&result));

  EXPECT_TRUE(result.failure_called);
  EXPECT_FALSE(result.success_called);
  EXPECT_EQ(crdtp::DispatchCode::INVALID_PARAMS, result.response.Code());
  EXPECT_EQ(
      "Read offset is specificed for a stream that does not support "
      "random access",
      result.response.Message());
}

TEST_F(IOHandlerTest, ReadValidStreamReturnsData) {
  auto stream = base::MakeRefCounted<TestStream>(
      task_environment_.GetMainThreadTaskRunner(), "hello world");
  const std::string handle = stream->Register(io_context_.get());

  TestReadCallback::Result result;
  handler_.Read(handle, std::nullopt, 1024,
                std::make_unique<TestReadCallback>(&result));

  EXPECT_TRUE(result.success_called);
  EXPECT_FALSE(result.failure_called);
  EXPECT_EQ("hello world", result.data);
  EXPECT_TRUE(result.eof);
  ASSERT_TRUE(result.base64_encoded.has_value());
  EXPECT_FALSE(result.base64_encoded.value());
}

TEST_F(IOHandlerTest, CloseUnknownHandleFails) {
  Response response = handler_.Close("no-such-handle");
  EXPECT_EQ(crdtp::DispatchCode::INVALID_PARAMS, response.Code());
  EXPECT_EQ("Invalid stream handle", response.Message());
}

TEST_F(IOHandlerTest, CloseValidHandleSucceedsAndRemovesStream) {
  auto stream = base::MakeRefCounted<TestStream>(
      task_environment_.GetMainThreadTaskRunner(), "hello world");
  const std::string handle = stream->Register(io_context_.get());

  EXPECT_TRUE(io_context_->GetByHandle(handle));
  Response response = handler_.Close(handle);
  EXPECT_TRUE(response.IsSuccess());
  EXPECT_FALSE(io_context_->GetByHandle(handle));
}

}  // namespace content::protocol
