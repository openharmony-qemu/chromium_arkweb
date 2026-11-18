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
#include "arkweb/chromium_ext/third_party/crashpad/crashpad/handler/linux/crash_report_exception_handler_ext.h"

#include <gtest/gtest.h>

#include "third_party/crashpad/crashpad/snapshot/linux/process_snapshot_linux.h"
#include "third_party/crashpad/crashpad/util/linux/direct_ptrace_connection.h"
#include "third_party/crashpad/crashpad/util/linux/ptrace_client.h"

namespace crashpad {

class OhosDfxDataSourceTest : public testing ::Test {
 public:
  static void SetUpTestCase() {}
  static void TearDownTestCase() {}
  void SetUp() {}
  void TearDown() {}
};

class TestDelegate
    : public crashpad::MinidumpUserExtensionStreamDataSource::Delegate {
 public:
  bool ExtensionStreamDataSourceRead(const void* data, size_t size) override {
    return true;
  }
};

class TestConnection : public DirectPtraceConnection {
 public:
  explicit TestConnection(int pid) : pid_(pid) {}
  pid_t GetProcessID() override { return pid_; }
  bool ReadFileContents(const base::FilePath& path,
                        std::string* contents) override {
    *contents = "test maps content";
    return true;
  }

 private:
  int pid_;
};

TEST_F(OhosDfxDataSourceTest, OhosDfxDataSourceTest001) {
  const char* test_data = "test_data";
  size_t data_size = strlen(test_data);
  OhosDfxDataSource source(KMinidumpStreamTypeOhosDfxInfo, test_data,
                           data_size);

  TestDelegate delegate{};
  source.ReadStreamData(&delegate);
  source.ReadStreamData(nullptr);
  EXPECT_EQ(data_size, source.StreamDataSize());
}

TEST_F(OhosDfxDataSourceTest, OhosDfxDataSourceTest002) {
  const char* test_data = "";
  size_t data_size = strlen(test_data);
  OhosDfxDataSource source(KMinidumpStreamTypeOhosDfxInfo, test_data,
                           data_size);
  TestDelegate delegate{};
  source.ReadStreamData(&delegate);
  source.ReadStreamData(nullptr);
  EXPECT_EQ(data_size, source.StreamDataSize());
}

TEST_F(OhosDfxDataSourceTest, OhosDfxDataSourceTest003) {
  int test_pid = getpid();
  TestConnection connection(test_pid);
  OhosUserStreamDataSource source(&connection);
  ProcessSnapshotLinux process_snapshot{};
  std::unique_ptr<MinidumpUserExtensionStreamDataSource> stream_data =
      source.ProduceStreamData(&process_snapshot);
  EXPECT_NE(stream_data, nullptr);
  EXPECT_EQ(KMinidumpStreamTypeOhosDfxInfo, stream_data->stream_type());
}

// Delegate that records the data read from the extension stream so the
// payload can be verified by the tests below.
class RecordingDelegate
    : public crashpad::MinidumpUserExtensionStreamDataSource::Delegate {
 public:
  bool ExtensionStreamDataSourceRead(const void* data, size_t size) override {
    data_.clear();
    if (data != nullptr && size > 0) {
      const uint8_t* bytes = static_cast<const uint8_t*>(data);
      data_.assign(bytes, bytes + size);
    }
    size_ = size;
    return true;
  }
  std::vector<uint8_t> data_;
  size_t size_ = 0;
};

// Connection whose ReadFileContents always fails, used to cover the
// "read maps failed!!" fallback branch of ProduceStreamData.
class TestConnectionReadFail : public DirectPtraceConnection {
 public:
  explicit TestConnectionReadFail(int pid) : pid_(pid) {}
  pid_t GetProcessID() override { return pid_; }
  bool ReadFileContents(const base::FilePath& path,
                        std::string* contents) override {
    return false;
  }

 private:
  int pid_;
};

// Verify the stream payload content matches what was passed in.
TEST_F(OhosDfxDataSourceTest, OhosDfxDataSourceTest004) {
  const char* test_data = "ohos dfx payload";
  size_t data_size = strlen(test_data);
  OhosDfxDataSource source(KMinidumpStreamTypeOhosDfxInfo, test_data,
                           data_size);

  RecordingDelegate delegate{};
  EXPECT_TRUE(source.ReadStreamData(&delegate));
  EXPECT_EQ(data_size, delegate.size_);
  EXPECT_EQ(0, memcmp(test_data, delegate.data_.data(), data_size));
  EXPECT_EQ(data_size, source.StreamDataSize());
}

// Cover the memcpy failure branch: null data with a non-zero size.
TEST_F(OhosDfxDataSourceTest, OhosDfxDataSourceTest005) {
  size_t data_size = 16;
  OhosDfxDataSource source(KMinidumpStreamTypeOhosDfxInfo, nullptr, data_size);

  // The buffer is still resized even though the copy fails, leaving the
  // payload zero-filled.
  EXPECT_EQ(data_size, source.StreamDataSize());
  RecordingDelegate delegate{};
  EXPECT_TRUE(source.ReadStreamData(&delegate));
  EXPECT_EQ(data_size, delegate.size_);
  for (size_t i = 0; i < delegate.data_.size(); ++i) {
    EXPECT_EQ(0, delegate.data_[i]);
  }
}

// Cover the branch where ReadFileContents fails and the fallback text
// "read maps failed!!" is used as the stream payload.
TEST_F(OhosDfxDataSourceTest, OhosDfxDataSourceTest006) {
  int test_pid = getpid();
  TestConnectionReadFail connection(test_pid);
  OhosUserStreamDataSource source(&connection);
  ProcessSnapshotLinux process_snapshot{};
  std::unique_ptr<MinidumpUserExtensionStreamDataSource> stream_data =
      source.ProduceStreamData(&process_snapshot);
  EXPECT_NE(stream_data, nullptr);
  EXPECT_EQ(KMinidumpStreamTypeOhosDfxInfo, stream_data->stream_type());

  const char kFallback[] = "read maps failed!!";
  EXPECT_EQ(strlen(kFallback), stream_data->StreamDataSize());
  OhosDfxDataSource* dfx_source =
      static_cast<OhosDfxDataSource*>(stream_data.get());
  RecordingDelegate delegate{};
  EXPECT_TRUE(dfx_source->ReadStreamData(&delegate));
  EXPECT_EQ(strlen(kFallback), delegate.size_);
  EXPECT_EQ(0, memcmp(kFallback, delegate.data_.data(), strlen(kFallback)));
}

// Cover the empty-maps branch: ReadFileContents succeeds with empty content.
class TestConnectionEmptyContent : public DirectPtraceConnection {
 public:
  explicit TestConnectionEmptyContent(int pid) : pid_(pid) {}
  pid_t GetProcessID() override { return pid_; }
  bool ReadFileContents(const base::FilePath& path,
                        std::string* contents) override {
    contents->clear();
    return true;
  }

 private:
  int pid_;
};

TEST_F(OhosDfxDataSourceTest, OhosDfxDataSourceTest007) {
  int test_pid = getpid();
  TestConnectionEmptyContent connection(test_pid);
  OhosUserStreamDataSource source(&connection);
  ProcessSnapshotLinux process_snapshot{};
  std::unique_ptr<MinidumpUserExtensionStreamDataSource> stream_data =
      source.ProduceStreamData(&process_snapshot);
  EXPECT_NE(stream_data, nullptr);
  EXPECT_EQ(KMinidumpStreamTypeOhosDfxInfo, stream_data->stream_type());
  EXPECT_EQ(0u, stream_data->StreamDataSize());
}
}  // namespace crashpad
