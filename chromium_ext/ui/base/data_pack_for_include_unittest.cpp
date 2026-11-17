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

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

// Include arkweb adapter headers first to set include guards before any
// transitive include might pull in the third_party version with the same guard.
#include "arkweb/ohos_adapter_ndk/interfaces/mock/mock_ohos_adapter_helper.h"
#include "arkweb/ohos_adapter_ndk/interfaces/ohos_adapter_helper.h"

#include "base/files/file.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/memory/raw_ptr.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/zlib/google/compression_utils.h"
#include "ui/base/resource/data_pack.h"
#include "ui/base/resource/resource_handle.h"
#include "ui/base/resource/resource_scale_factor.h"

// clang-format off
#define private public
#include "arkweb/chromium_ext/ui/base/data_pack_for_include.h"
#undef private
// clang-format on

using namespace testing;

namespace ui {
namespace {

class MockOhosResourceAdapter : public OHOS::NWeb::OhosResourceAdapter {
 public:
  MOCK_METHOD(
      bool,
      GetRawFileData,
      (const std::string& rawFile, size_t& len, uint8_t** dest, bool isSys),
      (override));
  MOCK_METHOD(std::shared_ptr<OHOS::NWeb::OhosFileMapper>,
              GetRawFileMapper,
              (const std::string& rawFile, bool isSys),
              (override));
  MOCK_METHOD(bool,
              IsRawFileExist,
              (const std::string& rawFile, bool isSys),
              (override));
  MOCK_METHOD(
      bool,
      GetRawFileLastModTime,
      (const std::string& rawFile, uint16_t& date, uint16_t& time, bool isSys),
      (override));
  MOCK_METHOD(bool,
              GetRawFileLastModTime,
              (const std::string& rawFile, time_t& time, bool isSys),
              (override));
  MOCK_METHOD(std::string, GetSystemLanguage, (), (override));
};

class MockOhosFileMapper : public OHOS::NWeb::OhosFileMapper {
 public:
  MOCK_METHOD(int32_t, GetFd, (), (override));
  MOCK_METHOD(int32_t, GetOffset, (), (override));
  MOCK_METHOD(std::string, GetFileName, (), (override));
  MOCK_METHOD(bool, IsCompressed, (), (override));
  MOCK_METHOD(void*, GetDataPtr, (), (override));
  MOCK_METHOD(size_t, GetDataLen, (), (override));
  // clang-format off
  MOCK_METHOD(bool, UnzipData, (uint8_t** dest, size_t& len), (override));
  // clang-format on
};

// Build a valid pak payload via DataPack::WritePack so that LoadImpl succeeds
// when the mapper data is fed through MemoryMappedFile::SetOhosFileMapper.
std::string BuildValidPakData() {
  base::ScopedTempDir dir;
  EXPECT_TRUE(dir.CreateUniqueTempDir());
  base::FilePath file = dir.GetPath().Append(FILE_PATH_LITERAL("data.pak"));

  std::string one("one");
  std::string two("two");
  std::map<uint16_t, std::string_view> resources;
  resources.emplace(1, std::string_view(one));
  resources.emplace(2, std::string_view(two));
  EXPECT_TRUE(DataPack::WritePack(file, resources, ResourceHandle::BINARY));

  std::string data;
  EXPECT_TRUE(base::ReadFileToString(file, &data));
  return data;
}

class DataPackForIncludeTest : public ::testing::Test {
 protected:
  void SetUp() override {
    mock_helper_ = std::make_unique<OHOS::NWeb::MockOhosAdapterHelper>();
    OHOS::NWeb::OhosAdapterHelper::SetInstance(mock_helper_.get());
    mock_resource_adapter_ = std::make_unique<MockOhosResourceAdapter>();
    resource_adapter_ptr_ = mock_resource_adapter_.get();
  }

  void TearDown() override {
    OHOS::NWeb::OhosAdapterHelper::SetInstance(nullptr);
    mock_helper_.reset();
    mock_resource_adapter_.reset();
  }

  void ExpectGetResourceAdapter() {
    EXPECT_CALL(*mock_helper_, GetResourceAdapter(testing::_))
        .WillOnce(testing::Return(
            testing::ByMove(std::move(mock_resource_adapter_))));
  }

  std::unique_ptr<OHOS::NWeb::MockOhosAdapterHelper> mock_helper_;
  std::unique_ptr<MockOhosResourceAdapter> mock_resource_adapter_;
  MockOhosResourceAdapter* resource_adapter_ptr_;
};

}  // namespace

TEST_F(DataPackForIncludeTest, SwapPathName_FromEmpty) {
  std::string copy;
  DataPackUtil::SwapPathName("hello", copy, "", "x");
  // `from` empty -> logs error, `copy` stays untouched (initial empty).
  EXPECT_EQ(copy, "");
}

TEST_F(DataPackForIncludeTest, SwapPathName_NoMatchKeepsOrigin) {
  std::string copy;
  DataPackUtil::SwapPathName("abc", copy, "x", "y");
  EXPECT_EQ(copy, "abc");
}

TEST_F(DataPackForIncludeTest, SwapPathName_SingleMatch) {
  std::string copy;
  DataPackUtil::SwapPathName("xxx_100_percent.pak", copy, "xxx", "arkweb");
  EXPECT_EQ(copy, "arkweb_100_percent.pak");
}

TEST_F(DataPackForIncludeTest, SwapPathName_MultipleMatches) {
  std::string copy;
  DataPackUtil::SwapPathName("ababab", copy, "ab", "a");
  EXPECT_EQ(copy, "aaa");
}

TEST_F(DataPackForIncludeTest, SwapPathName_EmptyOrigin) {
  std::string copy;
  DataPackUtil::SwapPathName("", copy, "a", "b");
  EXPECT_EQ(copy, "");
}

TEST_F(DataPackForIncludeTest, SwapPathName_EmptyTo) {
  std::string copy;
  DataPackUtil::SwapPathName("hello", copy, "l", "");
  EXPECT_EQ(copy, "heo");
}

TEST_F(DataPackForIncludeTest, LoadFromPathExt_AdapterIsNull) {
  auto data_pack = std::make_unique<DataPack>(k100Percent);
  EXPECT_CALL(*mock_helper_, GetResourceAdapter(testing::_))
      .WillOnce(testing::Return(testing::ByMove(nullptr)));
  EXPECT_FALSE(DataPackUtil::LoadFromPathExt(data_pack.get(),
                                             base::FilePath("resources.pak")));
}

TEST_F(DataPackForIncludeTest, LoadFromPathExt_FileMapperIsNull) {
  ExpectGetResourceAdapter();
  EXPECT_CALL(*resource_adapter_ptr_, GetRawFileMapper(testing::_, true))
      .WillOnce(testing::Return(nullptr));
  auto data_pack = std::make_unique<DataPack>(k100Percent);
  EXPECT_FALSE(DataPackUtil::LoadFromPathExt(data_pack.get(),
                                             base::FilePath("resources.pak")));
}

TEST_F(DataPackForIncludeTest, LoadFromPathExt_UnsupportedScaleFactor) {
  // k300Percent not in kPakFileNameHapMap, "resources.pak" not a locale ->
  // GetPathFromHap fails before touching the adapter.
  auto data_pack = std::make_unique<DataPack>(k300Percent);
  EXPECT_FALSE(DataPackUtil::LoadFromPathExt(data_pack.get(),
                                             base::FilePath("resources.pak")));
}

TEST_F(DataPackForIncludeTest, LoadFromPathExt_LocaleFileUsesLocaleDir) {
  // A supported locale pak name is resolved to the locales rawfile dir,
  // regardless of the original directory part of |path|.
  ExpectGetResourceAdapter();
  EXPECT_CALL(*resource_adapter_ptr_,
              GetRawFileMapper("resources/rawfile/locales/en-US.pak", true))
      .WillOnce(testing::Return(nullptr));
  auto data_pack = std::make_unique<DataPack>(k100Percent);
  EXPECT_FALSE(DataPackUtil::LoadFromPathExt(
      data_pack.get(), base::FilePath("some/dir/en-US.pak")));
}

TEST_F(DataPackForIncludeTest, LoadFromPathExt_UnsupportedLocaleFile) {
  // "xx-YY.pak" is not in supportLocaleList and k300Percent has no map entry.
  auto data_pack = std::make_unique<DataPack>(k300Percent);
  EXPECT_FALSE(DataPackUtil::LoadFromPathExt(data_pack.get(),
                                             base::FilePath("xx-YY.pak")));
}

TEST_F(DataPackForIncludeTest,
       LoadFromPathExt_ScaleFactorNoneUsesResourcesPak) {
  ExpectGetResourceAdapter();
  EXPECT_CALL(*resource_adapter_ptr_,
              GetRawFileMapper("resources/rawfile/resources.pak", true))
      .WillOnce(testing::Return(nullptr));
  auto data_pack = std::make_unique<DataPack>(kScaleFactorNone);
  EXPECT_FALSE(DataPackUtil::LoadFromPathExt(data_pack.get(),
                                             base::FilePath("resources.pak")));
}

TEST_F(DataPackForIncludeTest, LoadFromPathExt_ScaleFactor200Uses200Pak) {
  ExpectGetResourceAdapter();
  EXPECT_CALL(
      *resource_adapter_ptr_,
      GetRawFileMapper("resources/rawfile/chrome_200_percent.pak", true))
      .WillOnce(testing::Return(nullptr));
  auto data_pack = std::make_unique<DataPack>(k200Percent);
  EXPECT_FALSE(DataPackUtil::LoadFromPathExt(
      data_pack.get(), base::FilePath("chrome_200_percent.pak")));
}

TEST_F(DataPackForIncludeTest, LoadFromPathExt_DirectoryPathExtractsFileName) {
  // ExtractFileName strips the directory, so the map lookup still hits and
  // the mapped rawfile path (not the original path) is used.
  ExpectGetResourceAdapter();
  EXPECT_CALL(
      *resource_adapter_ptr_,
      GetRawFileMapper("resources/rawfile/chrome_100_percent.pak", true))
      .WillOnce(testing::Return(nullptr));
  auto data_pack = std::make_unique<DataPack>(k100Percent);
  EXPECT_FALSE(DataPackUtil::LoadFromPathExt(
      data_pack.get(), base::FilePath("assets/chrome_100_percent.pak")));
}

TEST_F(DataPackForIncludeTest, LoadFromPathExt_UncompressedSuccess) {
  std::string pak_data = BuildValidPakData();
  auto mapper = std::make_shared<MockOhosFileMapper>();
  EXPECT_CALL(*mapper, IsCompressed()).WillRepeatedly(testing::Return(false));
  EXPECT_CALL(*mapper, GetDataPtr())
      .WillRepeatedly(
          testing::Return(reinterpret_cast<void*>(pak_data.data())));
  EXPECT_CALL(*mapper, GetDataLen())
      .WillRepeatedly(testing::Return(pak_data.size()));

  ExpectGetResourceAdapter();
  EXPECT_CALL(*resource_adapter_ptr_, GetRawFileMapper(testing::_, true))
      .WillOnce(testing::Return(mapper));

  auto data_pack = std::make_unique<DataPack>(k100Percent);
  EXPECT_TRUE(DataPackUtil::LoadFromPathExt(data_pack.get(),
                                            base::FilePath("resources.pak")));
  EXPECT_TRUE(data_pack->HasResource(1));
  EXPECT_EQ(data_pack->GetStringView(1),
            std::make_optional(std::string_view("one")));
}

TEST_F(DataPackForIncludeTest, LoadFromPathExt_UncompressedCorruptData) {
  std::string corrupt_data("not-a-pak-file");
  auto mapper = std::make_shared<MockOhosFileMapper>();
  EXPECT_CALL(*mapper, IsCompressed()).WillRepeatedly(testing::Return(false));
  EXPECT_CALL(*mapper, GetDataPtr())
      .WillRepeatedly(
          testing::Return(reinterpret_cast<void*>(corrupt_data.data())));
  EXPECT_CALL(*mapper, GetDataLen())
      .WillRepeatedly(testing::Return(corrupt_data.size()));

  ExpectGetResourceAdapter();
  EXPECT_CALL(*resource_adapter_ptr_, GetRawFileMapper(testing::_, true))
      .WillOnce(testing::Return(mapper));

  auto data_pack = std::make_unique<DataPack>(k100Percent);
  EXPECT_FALSE(DataPackUtil::LoadFromPathExt(data_pack.get(),
                                             base::FilePath("resources.pak")));
}

TEST_F(DataPackForIncludeTest, LoadFromPathExt_GzipBranchSuccess) {
  std::string pak_data = BuildValidPakData();
  std::string compressed;
  ASSERT_TRUE(
      compression::GzipCompress(base::as_byte_span(pak_data), &compressed));

  auto mapper = std::make_shared<MockOhosFileMapper>();
  EXPECT_CALL(*mapper, IsCompressed()).WillRepeatedly(testing::Return(false));
  EXPECT_CALL(*mapper, GetDataPtr())
      .WillRepeatedly(
          testing::Return(reinterpret_cast<void*>(compressed.data())));
  EXPECT_CALL(*mapper, GetDataLen())
      .WillRepeatedly(testing::Return(compressed.size()));

  ExpectGetResourceAdapter();
  EXPECT_CALL(*resource_adapter_ptr_, GetRawFileMapper(testing::_, true))
      .WillOnce(testing::Return(mapper));

  auto data_pack = std::make_unique<DataPack>(k100Percent);
  // Mapper data carries gzip magic -> HasGZipHeader true -> GzipUncompress
  // succeeds -> LoadImpl(StringDataSource) on decompressed pak data.
  EXPECT_TRUE(DataPackUtil::LoadFromPathExt(data_pack.get(),
                                            base::FilePath("resources.pak")));
  EXPECT_TRUE(data_pack->HasResource(1));
  EXPECT_EQ(data_pack->GetStringView(1),
            std::make_optional(std::string_view("one")));
}

TEST_F(DataPackForIncludeTest, LoadFromPathExt_CompressedMapperUnzipSuccess) {
  // IsCompressed() true -> MemoryMappedFileExt calls UnzipData and uses the
  // returned buffer instead of GetDataPtr()/GetDataLen().
  std::string pak_data = BuildValidPakData();
  auto mapper = std::make_shared<MockOhosFileMapper>();
  EXPECT_CALL(*mapper, IsCompressed()).WillRepeatedly(testing::Return(true));
  EXPECT_CALL(*mapper, UnzipData(testing::_, testing::_))
      .WillOnce([&pak_data](uint8_t** dest, size_t& len) {
        *dest = reinterpret_cast<uint8_t*>(pak_data.data());
        len = pak_data.size();
        return true;
      });
  // GetDataLen() is still queried for the log message, but the payload comes
  // from UnzipData().
  EXPECT_CALL(*mapper, GetDataLen()).WillRepeatedly(testing::Return(0));

  ExpectGetResourceAdapter();
  EXPECT_CALL(*resource_adapter_ptr_, GetRawFileMapper(testing::_, true))
      .WillOnce(testing::Return(mapper));

  auto data_pack = std::make_unique<DataPack>(k100Percent);
  EXPECT_TRUE(DataPackUtil::LoadFromPathExt(data_pack.get(),
                                            base::FilePath("resources.pak")));
  EXPECT_TRUE(data_pack->HasResource(1));
}

TEST_F(DataPackForIncludeTest, LoadFromPathExt_GzipBranchUncompressFail) {
  std::string corrupt_compressed("\x1f\x8b\x08 not really gzip data");
  auto mapper = std::make_shared<MockOhosFileMapper>();
  EXPECT_CALL(*mapper, IsCompressed()).WillRepeatedly(testing::Return(false));
  EXPECT_CALL(*mapper, GetDataPtr())
      .WillRepeatedly(
          testing::Return(reinterpret_cast<void*>(corrupt_compressed.data())));
  EXPECT_CALL(*mapper, GetDataLen())
      .WillRepeatedly(testing::Return(corrupt_compressed.size()));

  ExpectGetResourceAdapter();
  EXPECT_CALL(*resource_adapter_ptr_, GetRawFileMapper(testing::_, true))
      .WillOnce(testing::Return(mapper));

  auto data_pack = std::make_unique<DataPack>(k100Percent);
  // Data starts with gzip magic but is not valid gzip -> GzipUncompress fails
  // -> LoadFromPathExt returns false.
  EXPECT_FALSE(DataPackUtil::LoadFromPathExt(data_pack.get(),
                                             base::FilePath("resources.pak")));
}

}  // namespace ui
