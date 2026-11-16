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

#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"

#define private public
#include "arkweb/ohos_adapter_ndk/distributeddatamgr_adapter/ohos_web_snapshot_data_base.h"
#undef private

#include "nweb_stats_ut_stage.h"

namespace OHOS::NWeb {
namespace {
OH_Rdb_Config g_RdbConfig = {0};        // for version test;
OH_Rdb_Store* g_TmpRdbStore = nullptr;  // for nullptr test
std::string g_DbDir;  // keep alive for g_RdbConfig.dataBaseDir pointer
const int64_t BYTE_PER_MB = 1024LL * 1024;
const int64_t MICRO_SECONDS_PER_DAY = 1000LL * 1000 * 3600 * 24;

#define STR(prefix, suffix) (#prefix + std::to_string(suffix))

int64_t GetCurrentTime() {
  auto currentTimeStamp = std::chrono::system_clock::now().time_since_epoch();
  return std::chrono::duration_cast<std::chrono::microseconds>(currentTimeStamp)
      .count();
}
}  // namespace

// Verifies the lcpTime of several snapshot items at once so test bodies stay
// within the CodeCheck 50-non-blank-line limit.
void CheckLcpTimes(OhosWebSnapshotDataBase& dataBase,
                   std::initializer_list<int64_t> keys,
                   std::initializer_list<int32_t> lcp_times) {
  auto key = keys.begin();
  auto lcp_time = lcp_times.begin();
  for (; key != keys.end() && lcp_time != lcp_times.end(); ++key, ++lcp_time) {
    EXPECT_EQ(dataBase.GetSnapshotDataItem(*key).lcpTime, *lcp_time);
  }
}

// Builds a SnapshotDataItem with the common test fields.
SnapshotDataItem MakeSnapshotItem(const std::string& whole_path,
                                  const std::string& static_path,
                                  int32_t lcp_time,
                                  int64_t size_mb) {
  SnapshotDataItem item;
  item.wholePath = whole_path;
  item.staticPath = static_path;
  item.historySimilarity = 0.8;
  item.lcpTime = lcp_time;
  item.snapShotFileSize = size_mb * BYTE_PER_MB;
  item.snapShotFileTime = GetCurrentTime();
  item.preferenceHash = 1234;
  item.width = 1080;
  item.height = 2280;
  return item;
}

// Descriptor for one InsertInnerDays call.
struct InnerItemSpec {
  int64_t key = 0;
  std::string whole_path;
  std::string static_path;
  int32_t lcp_time = 0;
  int64_t size_mb = 0;
  int64_t days = 0;
};

// Inserts one DataBaseDataItem built from MakeSnapshotItem with an expiration
// time expressed in days relative to now.
void InsertInnerDays(OhosWebSnapshotDataBase& dataBase,
                     const InnerItemSpec& spec) {
  OhosWebSnapshotDataBase::DataBaseDataItem data;
  data.snapshotData = MakeSnapshotItem(spec.whole_path, spec.static_path,
                                       spec.lcp_time, spec.size_mb);
  data.expirationTime = GetCurrentTime() + spec.days * MICRO_SECONDS_PER_DAY;
  dataBase.InsertInner(spec.key, data);
}

class OhosWebSnapshotDataBaseTest : public testing::Test {
 public:
  static void SetUpTestCase() {
    // Open the singleton once so rdbStore_ is initialized.
    OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();
    (void)dataBase;
  }

  static void TearDownTestCase() {}

  void SetUp() override {
    ASSERT_TRUE(temp_dir_.CreateUniqueTempDir());
    g_DbDir = temp_dir_.GetPath().value() + "/web";
    ASSERT_TRUE(base::CreateDirectory(base::FilePath(g_DbDir)));

    OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();
    // Close any previously opened store (from a prior test or the
    // singleton constructor) and reset in-memory state so each test
    // starts from a clean, isolated database.
    if (dataBase.rdbStore_ != nullptr) {
      OH_Rdb_CloseStore(dataBase.rdbStore_);
      dataBase.rdbStore_ = nullptr;
    }
    dataBase.dataBaseDeleteCallbacks_.clear();
    dataBase.dataBaseMap_.clear();
    dataBase.totalSnapShotFileBytes_ = 0;

    g_RdbConfig.selfSize = sizeof(OH_Rdb_Config);
    g_RdbConfig.dataBaseDir = g_DbDir.c_str();
    g_RdbConfig.bundleName = "com.example.myapplication";
    g_RdbConfig.storeName = "web_snapshot.db";
    g_RdbConfig.area = Rdb_SecurityArea::RDB_SECURITY_AREA_EL2;
    g_RdbConfig.securityLevel = OH_Rdb_SecurityLevel::S3;
    dataBase.GetOrOpen(g_RdbConfig);
    ASSERT_NE(dataBase.rdbStore_, nullptr);
    dataBase.SetBlanklessLoadingCacheCapacity(30);
  }

  void TearDown() override {
    OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();
    dataBase.dataBaseDeleteCallbacks_.clear();
    if (dataBase.rdbStore_ != nullptr) {
      dataBase.ClearSnapshotDataItem({});
      OH_Rdb_CloseStore(dataBase.rdbStore_);
      dataBase.rdbStore_ = nullptr;
    }
    dataBase.dataBaseMap_.clear();
    dataBase.totalSnapShotFileBytes_ = 0;
  }

 protected:
  base::ScopedTempDir temp_dir_;
};

class OhosWebSnapshotDataBaseCallbackUt
    : public OhosWebSnapshotDataBaseCallback {
 public:
  OhosWebSnapshotDataBaseCallbackUt(
      const std::unordered_set<std::string>& existSet,
      const std::vector<std::string>& deleteVector,
      uint32_t clearTimes)
      : expectExistSet_(std::move(existSet)),
        expectDeleteVector_(std::move(deleteVector)),
        expectClearTimes_(clearTimes) {}

  ~OhosWebSnapshotDataBaseCallbackUt() override {
    EXPECT_EQ(0, expectDeleteVector_.size());
    EXPECT_EQ(realClearTimes_, expectClearTimes_);
    EXPECT_EQ(realExistTimes_, 1);
    EXPECT_EQ(TimesToDelete_, 0);
  }

  void OnDataDelete(const std::string& path) override {
    TimesToDelete_--;
    EXPECT_EQ(path, expectDeleteVector_[0]);
    expectDeleteVector_.erase(expectDeleteVector_.begin());
  }

  void OnDataExist(const std::unordered_set<std::string>& existPaths) override {
    EXPECT_EQ(existPaths, expectExistSet_);
    realExistTimes_++;
  }

  void OnDataClear() override { realClearTimes_++; }

  void StartToDelete(uint32_t times) {
    EXPECT_EQ(TimesToDelete_, 0);
    TimesToDelete_ = times;
  }

  void StopToDelete() {
    EXPECT_EQ(TimesToDelete_, 0);
    TimesToDelete_ = 0;
  }

 private:
  std::unordered_set<std::string> expectExistSet_;
  std::vector<std::string> expectDeleteVector_;
  uint32_t expectClearTimes_;
  uint32_t realClearTimes_ = 0;
  uint32_t realExistTimes_ = 0;
  uint32_t TimesToDelete_ = 0;
};

TEST_F(OhosWebSnapshotDataBaseTest, GetInstanceNoHookTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();
  std::swap(dataBase.rdbStore_, g_TmpRdbStore);

  EXPECT_EQ(dataBase.rdbStore_, nullptr);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(20), 0);

  std::swap(dataBase.rdbStore_, g_TmpRdbStore);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetOrOpenLowVersionTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(1, {"w1", "s1", 0.8, 10, 3450000,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, 10);
  int version = 0;
  EXPECT_EQ(OH_Rdb_GetVersion(dataBase.rdbStore_, &version), 0);
  if (version > 1) {
    EXPECT_EQ(OH_Rdb_SetVersion(dataBase.rdbStore_, version - 1), 0);
    EXPECT_EQ(OH_Rdb_CloseStore(dataBase.rdbStore_), 0);
    dataBase.rdbStore_ = nullptr;
    dataBase.GetOrOpen(g_RdbConfig);
    dataBase.ClearMap();
    dataBase.GetAllInfo();
    EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
    EXPECT_EQ(OH_Rdb_SetVersion(dataBase.rdbStore_, version), 0);
  }
}

TEST_F(OhosWebSnapshotDataBaseTest, GetOrOpenHighVersionTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(1, {"w1", "s1", 0.8, 10, 3450000,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, 10);
  int version = 0;
  EXPECT_EQ(OH_Rdb_GetVersion(dataBase.rdbStore_, &version), 0);
  EXPECT_EQ(OH_Rdb_SetVersion(dataBase.rdbStore_, version + 1), 0);
  EXPECT_EQ(OH_Rdb_CloseStore(dataBase.rdbStore_), 0);
  dataBase.rdbStore_ = nullptr;
  dataBase.GetOrOpen(g_RdbConfig);
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(OH_Rdb_SetVersion(dataBase.rdbStore_, version), 0);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetOrOpenMatchVersionTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(1, {"w1", "s1", 0.8, 10, 3450000,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, 10);
  int version = 0;
  EXPECT_EQ(OH_Rdb_GetVersion(dataBase.rdbStore_, &version), 0);
  EXPECT_EQ(OH_Rdb_CloseStore(dataBase.rdbStore_), 0);
  dataBase.rdbStore_ = nullptr;
  dataBase.GetOrOpen(g_RdbConfig);
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, 10);
  EXPECT_EQ(OH_Rdb_SetVersion(dataBase.rdbStore_, version), 0);
}

TEST_F(OhosWebSnapshotDataBaseTest, RdbNullptrTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();
  std::swap(dataBase.rdbStore_, g_TmpRdbStore);

  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(1, {"w1", "s1", 0.8, 10, 3450000,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      false);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  dataBase.ClearSnapshotDataItem({});
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(20), 0);
  EXPECT_EQ(dataBase.GetCapacityInByte(), 0);

  std::swap(dataBase.rdbStore_, g_TmpRdbStore);
}

TEST_F(OhosWebSnapshotDataBaseTest, InsertSnapshotDataItemOverCapacityTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(1, {"w1", "s1", 0.8, 10, 50 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      false);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
}

TEST_F(OhosWebSnapshotDataBaseTest, InsertSnapshotDataItemOverNumberTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(1, {"w1", "", 0.8, 10, 0.5 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(2, {"", "s2", 0.8, 20, 0.5 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  std::vector<std::string> deleteVector = {"w1", "s2"};
  for (int32_t key = 3; key <= 500; key++) {
    deleteVector.push_back(STR(w, key));
    deleteVector.push_back(STR(s, key));
  }
  std::unordered_set<std::string> existSet = {"w1", "s2"};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  for (int32_t key = 3; key <= 1010; key++) {
    if (key > 1000) {
      callback->StartToDelete(key <= 1002 ? 1 : 2);
    }
    EXPECT_EQ(
        dataBase.InsertSnapshotDataItem(
            key, {STR(w, key), STR(s, key), 0.8, key * 10, 0.02 * BYTE_PER_MB,
                  GetCurrentTime(), 1234, 1080, 2280}),
        true);
    if (key > 1000) {
      callback->StopToDelete();
    }
  }
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(10).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(11).lcpTime, 110);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1010).lcpTime, 10100);
  callback->StartToDelete(980);
  EXPECT_EQ(dataBase.InsertSnapshotDataItem(
                1011, {"w1011", "s1011", 0.8, 10110, 19.8 * BYTE_PER_MB,
                       GetCurrentTime(), 1234, 1080, 2280}),
            true);
  callback->StopToDelete();
  EXPECT_EQ(dataBase.GetSnapshotDataItem(11).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(20).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(501).lcpTime, 5010);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1010).lcpTime, 10100);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1011).lcpTime, 10110);
}

TEST_F(OhosWebSnapshotDataBaseTest,
       InsertSnapshotDataItemAccumulationOverCapacityTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  std::vector<std::string> deleteVector = {"w5", "s5"};
  for (int32_t key = 1; key <= 10; key++) {
    if (key == 5) {
      continue;
    }
    deleteVector.push_back(STR(w, key));
    deleteVector.push_back(STR(s, key));
  }
  std::unordered_set<std::string> existSet = {};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  for (int32_t key = 1; key <= 20; key++) {
    dataBase.InsertSnapshotDataItem(
        key, {STR(w, key), STR(s, key), 0.8, key * 10, 1 * BYTE_PER_MB,
              GetCurrentTime(), 1234, 1080, 2280});
  }
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, 10);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(20).lcpTime, 200);
  callback->StartToDelete(20);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(5, {"w5", "s5", 0.8, 50, 20 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  callback->StopToDelete();
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(5).lcpTime, 50);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(10).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(11).lcpTime, 110);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(20).lcpTime, 200);
}

TEST_F(OhosWebSnapshotDataBaseTest, SetBlanklessLoadingCacheCapacity_1Test) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  std::unordered_set<std::string> existSet = {};
  std::vector<std::string> deleteVector = {};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 1);
  dataBase.RegisterDataBaseCallback(callback);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  for (int32_t key = 1; key <= 20; key++) {
    EXPECT_EQ(dataBase.InsertSnapshotDataItem(
                  key, {STR(w, key), STR(s, key), 0.8, key * 10,
                        1 * BYTE_PER_MB, GetCurrentTime(), 1234, 1080, 2280}),
              true);
  }
  EXPECT_EQ(dataBase.GetSnapshotDataItem(19).lcpTime, 190);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(20).lcpTime, 200);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(-1), 0);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(19).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(20).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetCapacityInByte(), 0);
}

TEST_F(OhosWebSnapshotDataBaseTest, SetBlanklessLoadingCacheCapacity1000Test) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  std::unordered_set<std::string> existSet = {};
  std::vector<std::string> deleteVector = {"w1", "s1"};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(1), 1);
  for (int32_t key = 1; key <= 2; key++) {
    if (key > 1) {
      callback->StartToDelete(2);
    }
    EXPECT_EQ(dataBase.InsertSnapshotDataItem(
                  key, {STR(w, key), STR(s, key), 0.8, key * 10,
                        1 * BYTE_PER_MB, GetCurrentTime(), 1234, 1080, 2280}),
              true);
    if (key > 1) {
      callback->StopToDelete();
    }
  }
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, 20);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(1000), 100);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(3, {"w3", "s3", 0.8, 30, 1 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, 20);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(3).lcpTime, 30);
  EXPECT_EQ(dataBase.GetCapacityInByte(), 100 * BYTE_PER_MB);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetSnapshotDataItemTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  std::unordered_set<std::string> existSet = {};
  std::vector<std::string> deleteVector = {"w1", "w2", "s2", "s5"};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(1, {"w1", "", 0.8, 10, 1 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(2, {"w2", "s2", 0.8, 20, 1 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(3, {"w3", "s3", 0.8, 30, 50 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      false);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(
          4, {"w4", "s4", 0.8, 40, 0, GetCurrentTime(), 1234, 1080, 2280}),
      false);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(5, {"", "s5", 0.8, 50, 20 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  callback->StartToDelete(1);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(6, {"w6", "s6", 0.8, 60, 9 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  callback->StopToDelete();
  callback->StartToDelete(3);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(7, {"", "s7", 0.8, 70, 10 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  callback->StopToDelete();
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(8, {"w8", "s8", 0.8, 80, 10 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 3);
  CheckLcpTimes(
      dataBase, {1, 2, 3, 4, 5, 6, 7, 8},
      {INT32_MAX, INT32_MAX, INT32_MAX, INT32_MAX, INT32_MAX, 60, 70, 80});
}

TEST_F(OhosWebSnapshotDataBaseTest, InsertSnapshotDataItemTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  std::unordered_set<std::string> existSet = {};
  std::vector<std::string> deleteVector = {"w1", "w4", "s7", "w3", "w6", "s6",
                                           "w9", "s9", "s5", "w2", "s2"};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  InsertInnerDays(dataBase, {1, "w1", "", 10, 10, -14});
  InsertInnerDays(dataBase, {2, "w2", "s2", 20, 5, 14});
  InsertInnerDays(dataBase, {3, "w3", "", 30, 50, 0});
  InsertInnerDays(dataBase, {4, "w4", "", 40, 0, -1});
  InsertInnerDays(dataBase, {5, "", "s5", 50, 0, 8});
  InsertInnerDays(dataBase, {6, "w6", "s6", 60, 20, 1});
  InsertInnerDays(dataBase, {7, "", "s7", 70, 10, -1});
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 7);
  CheckLcpTimes(dataBase, {1, 2, 3, 4, 5, 6, 7},
                {INT32_MAX, 20, INT32_MAX, INT32_MAX, 50, 60, INT32_MAX});
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(8, {"w8", "s8", 0.8, 80, 38 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      false);
  callback->StartToDelete(6);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(9, {"w9", "s9", 0.8, 90, 18 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  callback->StopToDelete();
  callback->StartToDelete(5);
  EXPECT_EQ(dataBase.InsertSnapshotDataItem(
                10, {"w10", "s10", 0.8, 100, 28 * BYTE_PER_MB, GetCurrentTime(),
                     1234, 1080, 2280}),
            true);
  callback->StopToDelete();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 1);
  CheckLcpTimes(dataBase, {2, 3, 4, 5, 6, 7, 8, 9, 10},
                {INT32_MAX, INT32_MAX, INT32_MAX, INT32_MAX, INT32_MAX,
                 INT32_MAX, INT32_MAX, INT32_MAX, 100});
}

TEST_F(OhosWebSnapshotDataBaseTest, GetAllInfoTest001) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  std::unordered_set<std::string> existSet = {};
  std::vector<std::string> deleteVector = {};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  dataBase.InsertData(1, {{"w1", "s1", 0.8, 10, 1 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() - 7 * MICRO_SECONDS_PER_DAY});
  dataBase.InsertData(2, {{"w2", "s2", 0.8, 20, 5 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() + 7 * MICRO_SECONDS_PER_DAY});
  dataBase.InsertData(3, {{"w3", "s3", 0.8, 30, 20 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime()});
  dataBase.InsertData(4, {{"w4", "s4", 0.8, 40, 20 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime()});
  dataBase.InsertData(5, {{"w5", "s5", 0.8, 50, 10 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() + 5 * MICRO_SECONDS_PER_DAY});
  dataBase.InsertData(6, {{"w6", "s6", 0.8, 60, 10 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() + 1 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 3);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, 20);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(3).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(4).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(5).lcpTime, 50);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(6).lcpTime, 60);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetAllInfoTest002) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  std::unordered_set<std::string> existSet = {};
  std::vector<std::string> deleteVector = {};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  dataBase.InsertData(1, {{"w1", "s1", 0.8, 10, 1 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() - 7 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 0);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  dataBase.ClearMap();
  dataBase.dataBaseDeleteCallbacks_.clear();

  callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  dataBase.InsertData(2, {{"w2", "s2", 0.8, 20, 1 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() + 7 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 1);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, 20);
  dataBase.ClearMap();
  dataBase.dataBaseDeleteCallbacks_.clear();

  callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  dataBase.InsertData(3, {{"w3", "s3", 0.8, 30, 1 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() - 7 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 1);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, 20);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(3).lcpTime, INT32_MAX);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetAllInfoTest003) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  std::unordered_set<std::string> existSet = {};
  std::vector<std::string> deleteVector = {};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  dataBase.InsertData(1, {{"w1", "s1", 0.8, 10, 1 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() + 14 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 1);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, 10);
  dataBase.ClearMap();
  dataBase.dataBaseDeleteCallbacks_.clear();

  callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  dataBase.InsertData(2, {{"w2", "s2", 0.8, 20, 1 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime()});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 1);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, 10);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, INT32_MAX);
  dataBase.ClearMap();
  dataBase.dataBaseDeleteCallbacks_.clear();

  callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  dataBase.InsertData(3, {{"w3", "s3", 0.8, 30, 1 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() + 14 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 2);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, 10);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(3).lcpTime, 30);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetAllInfoTest004) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  std::unordered_set<std::string> existSet = {};
  std::vector<std::string> deleteVector = {};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  dataBase.InsertData(1, {{"w1", "s1", 0.8, 10, 50 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() + 7 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 0);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  dataBase.ClearMap();
  dataBase.dataBaseDeleteCallbacks_.clear();

  callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  dataBase.InsertData(2, {{"w2", "s2", 0.8, 20, 1 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() + 7 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 1);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, 20);
  dataBase.ClearMap();
  dataBase.dataBaseDeleteCallbacks_.clear();

  callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  dataBase.InsertData(3, {{"w3", "s3", 0.8, 30, 50 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() + 7 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 0);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(3).lcpTime, INT32_MAX);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetAllInfoTest005) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  std::unordered_set<std::string> existSet = {};
  std::vector<std::string> deleteVector = {};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  dataBase.InsertData(
      1, {{"w1", "s1", 0.8, 10, 0, GetCurrentTime(), 1234, 1080, 2280},
          GetCurrentTime() + 7 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 0);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  dataBase.ClearMap();
  dataBase.dataBaseDeleteCallbacks_.clear();

  callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  dataBase.InsertData(2, {{"w2", "s2", 0.8, 20, 1 * BYTE_PER_MB,
                           GetCurrentTime(), 1234, 1080, 2280},
                          GetCurrentTime() + 7 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 1);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, 20);
  dataBase.ClearMap();
  dataBase.dataBaseDeleteCallbacks_.clear();

  callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  dataBase.InsertData(
      3, {{"w3", "s3", 0.8, 30, 0, GetCurrentTime(), 1234, 1080, 2280},
          GetCurrentTime() + 7 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 0);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(3).lcpTime, INT32_MAX);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetAllInfoTest007) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  std::unordered_set<std::string> existSet = {};
  std::vector<std::string> deleteVector = {};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  for (int32_t key = 1; key <= 1000; key++) {
    dataBase.InsertData(
        key, {{STR(w, key), STR(s, key), 0.8, key * 10, 0.01 * BYTE_PER_MB,
               GetCurrentTime(), 1234, 1080, 2280},
              GetCurrentTime() + 7 * MICRO_SECONDS_PER_DAY});
  }
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 1000);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, 10);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1000).lcpTime, 10000);
  dataBase.ClearMap();
  dataBase.dataBaseDeleteCallbacks_.clear();

  callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  dataBase.InsertData(1001, {{"w1001", "s1001", 0.8, 10010, 0.01 * BYTE_PER_MB,
                              GetCurrentTime(), 1234, 1080, 2280},
                             GetCurrentTime() + 7 * MICRO_SECONDS_PER_DAY});
  dataBase.ClearMap();
  dataBase.GetAllInfo();
  EXPECT_EQ(dataBase.dataBaseMap_.size(), 0);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1000).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1001).lcpTime, INT32_MAX);
}

TEST_F(OhosWebSnapshotDataBaseTest, InsertSnapshotDataItemOverNumberTest1) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(1, {"w1", "", 0.8, 10, 0.5 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  EXPECT_EQ(dataBase.InsertSnapshotDataItem(
                2,
                {"", "s2", 0.8, 20, 0.5 * BYTE_PER_MB, GetCurrentTime(), 1234,
                 1080, 2280},
                GetCurrentTime() + 30 * MICRO_SECONDS_PER_DAY),
            true);
  std::vector<std::string> deleteVector = {"w1"};
  for (int32_t key = 3; key <= 1010; key++) {
    deleteVector.push_back(STR(w, key));
    deleteVector.push_back(STR(s, key));
  }
  deleteVector.push_back("s2");
  std::unordered_set<std::string> existSet = {"w1", "s2"};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  for (int32_t key = 3; key <= 1010; key++) {
    if (key > 1000) {
      callback->StartToDelete(key == 1001 ? 1 : 2);
    }
    EXPECT_EQ(
        dataBase.InsertSnapshotDataItem(
            key, {STR(w, key), STR(s, key), 0.8, key * 10, 0.02 * BYTE_PER_MB,
                  GetCurrentTime(), 1234, 1080, 2280}),
        true);
    if (key > 1000) {
      callback->StopToDelete();
    }
  }
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, 20);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(3).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(10).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(11).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(12).lcpTime, 120);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1010).lcpTime, 10100);
  callback->StartToDelete(1999);
  EXPECT_EQ(dataBase.InsertSnapshotDataItem(
                1011, {"w1011", "s1011", 0.8, 10110, 29.8 * BYTE_PER_MB,
                       GetCurrentTime(), 1234, 1080, 2280}),
            true);
  callback->StopToDelete();
}

TEST_F(OhosWebSnapshotDataBaseTest,
       InsertSnapshotDataItemAccumulationOverCapacityTest1) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  std::vector<std::string> deleteVector = {"w1", "s1", "w3", "s3",
                                           "w4", "s4", "w2", "s2"};
  std::unordered_set<std::string> existSet = {};
  auto callback = std::make_shared<OhosWebSnapshotDataBaseCallbackUt>(
      existSet, deleteVector, 0);
  dataBase.RegisterDataBaseCallback(callback);
  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  dataBase.InsertSnapshotDataItem(1, {"w1", "s1", 0.8, 10, 10 * BYTE_PER_MB,
                                      GetCurrentTime(), 1234, 1080, 2280});
  dataBase.InsertSnapshotDataItem(
      2,
      {"w2", "s2", 0.8, 20, 10 * BYTE_PER_MB, GetCurrentTime(), 1234, 1080,
       2280},
      GetCurrentTime() + 30 * MICRO_SECONDS_PER_DAY);
  dataBase.InsertSnapshotDataItem(3, {"w3", "s3", 0.8, 30, 10 * BYTE_PER_MB,
                                      GetCurrentTime(), 1234, 1080, 2280});
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, 10);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, 20);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(3).lcpTime, 30);
  callback->StartToDelete(4);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(4, {"w4", "s4", 0.8, 40, 15 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  callback->StopToDelete();
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, 20);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(3).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(4).lcpTime, 40);
  callback->StartToDelete(4);
  EXPECT_EQ(
      dataBase.InsertSnapshotDataItem(5, {"w5", "s5", 0.8, 50, 25 * BYTE_PER_MB,
                                          GetCurrentTime(), 1234, 1080, 2280}),
      true);
  callback->StopToDelete();
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(2).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(3).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(4).lcpTime, INT32_MAX);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(5).lcpTime, 50);
}

TEST_F(OhosWebSnapshotDataBaseTest, RegisterDataBaseCallbackNullptrTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  dataBase.RegisterDataBaseCallback(nullptr);
  EXPECT_EQ(dataBase.dataBaseDeleteCallbacks_.size(), 0U);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetAllInfoRdbNullptrTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();
  std::swap(dataBase.rdbStore_, g_TmpRdbStore);

  EXPECT_EQ(dataBase.rdbStore_, nullptr);
  dataBase.GetAllInfo();

  std::swap(dataBase.rdbStore_, g_TmpRdbStore);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetOrOpenBadConfigTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();
  const std::string not_a_directory = "not a directory";
  ASSERT_TRUE(
      base::WriteFile(base::FilePath(g_DbDir + "/notdir"), not_a_directory));

  OH_Rdb_Config config = {0};
  config.selfSize = sizeof(OH_Rdb_Config);
  std::string badDir = g_DbDir + "/notdir";
  config.dataBaseDir = badDir.c_str();
  config.bundleName = "com.example.myapplication";
  config.storeName = "web_snapshot.db";
  config.area = Rdb_SecurityArea::RDB_SECURITY_AREA_EL2;
  config.securityLevel = OH_Rdb_SecurityLevel::S3;

  OH_Rdb_Store* savedStore = dataBase.rdbStore_;
  dataBase.rdbStore_ = nullptr;
  dataBase.GetOrOpen(config);
  EXPECT_EQ(dataBase.rdbStore_, nullptr);
  dataBase.rdbStore_ = savedStore;
}

TEST_F(OhosWebSnapshotDataBaseTest, GetOrOpenCreateTableFailTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(OH_Rdb_SetVersion(dataBase.rdbStore_, 0), 0);
  EXPECT_EQ(OH_Rdb_CloseStore(dataBase.rdbStore_), 0);
  dataBase.rdbStore_ = nullptr;
  // The table already exists, so the CREATE TABLE statement fails and
  // GetOrOpen returns early with the store still valid.
  dataBase.GetOrOpen(g_RdbConfig);
  ASSERT_NE(dataBase.rdbStore_, nullptr);
  int version = -1;
  EXPECT_EQ(OH_Rdb_GetVersion(dataBase.rdbStore_, &version), 0);
  EXPECT_EQ(version, 0);
  EXPECT_EQ(OH_Rdb_SetVersion(dataBase.rdbStore_, 5), 0);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetOrOpenDropTableFailTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(OH_Rdb_Execute(dataBase.rdbStore_, "DROP TABLE snapshot;"), 0);
  EXPECT_EQ(OH_Rdb_Execute(dataBase.rdbStore_, "DROP TABLE databaseInfo;"), 0);
  EXPECT_EQ(OH_Rdb_SetVersion(dataBase.rdbStore_, 3), 0);
  EXPECT_EQ(OH_Rdb_CloseStore(dataBase.rdbStore_), 0);
  dataBase.rdbStore_ = nullptr;
  // The migration drops already missing tables (failure is logged) and
  // recreates the schema from scratch.
  dataBase.GetOrOpen(g_RdbConfig);
  ASSERT_NE(dataBase.rdbStore_, nullptr);
  int version = 0;
  EXPECT_EQ(OH_Rdb_GetVersion(dataBase.rdbStore_, &version), 0);
  EXPECT_EQ(version, 5);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetOrOpenCreateInfoTableFailTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(OH_Rdb_Execute(dataBase.rdbStore_, "DROP TABLE snapshot;"), 0);
  EXPECT_EQ(OH_Rdb_SetVersion(dataBase.rdbStore_, 0), 0);
  EXPECT_EQ(OH_Rdb_CloseStore(dataBase.rdbStore_), 0);
  dataBase.rdbStore_ = nullptr;
  // The databaseInfo table still exists, its CREATE TABLE statement fails
  // and GetOrOpen returns early after the snapshot table was recreated.
  dataBase.GetOrOpen(g_RdbConfig);
  ASSERT_NE(dataBase.rdbStore_, nullptr);
  int version = -1;
  EXPECT_EQ(OH_Rdb_GetVersion(dataBase.rdbStore_, &version), 0);
  EXPECT_EQ(version, 0);
  EXPECT_EQ(OH_Rdb_SetVersion(dataBase.rdbStore_, 5), 0);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetDatabaseInfoNoTableTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  EXPECT_EQ(OH_Rdb_Execute(dataBase.rdbStore_, "DROP TABLE databaseInfo;"), 0);
  // The query on a missing table yields a null cursor and leaves the
  // capacity untouched.
  dataBase.GetDatabaseInfo();
  EXPECT_EQ(dataBase.capacityInByte_, 30 * BYTE_PER_MB);
  EXPECT_EQ(
      OH_Rdb_Execute(
          dataBase.rdbStore_,
          "CREATE TABLE databaseInfo (uniqueKey INTEGER, capacity INTEGER);"),
      0);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetDatabaseInfoEmptyTableTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  EXPECT_EQ(OH_Rdb_Execute(dataBase.rdbStore_, "DELETE FROM databaseInfo;"), 0);
  // No row to iterate, the capacity stays untouched.
  dataBase.GetDatabaseInfo();
  EXPECT_EQ(dataBase.capacityInByte_, 30 * BYTE_PER_MB);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetDatabaseInfoCapacityColumnFailTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  EXPECT_EQ(OH_Rdb_Execute(dataBase.rdbStore_, "DROP TABLE databaseInfo;"), 0);
  EXPECT_EQ(OH_Rdb_Execute(dataBase.rdbStore_,
                           "CREATE TABLE databaseInfo (uniqueKey INTEGER);"),
            0);
  EXPECT_EQ(OH_Rdb_Execute(dataBase.rdbStore_,
                           "INSERT INTO databaseInfo VALUES (0);"),
            0);
  // The capacity column does not exist, the capacity stays untouched.
  dataBase.GetDatabaseInfo();
  EXPECT_EQ(dataBase.capacityInByte_, 30 * BYTE_PER_MB);
  EXPECT_EQ(OH_Rdb_Execute(dataBase.rdbStore_, "DROP TABLE databaseInfo;"), 0);
  EXPECT_EQ(
      OH_Rdb_Execute(
          dataBase.rdbStore_,
          "CREATE TABLE databaseInfo (uniqueKey INTEGER, capacity INTEGER);"),
      0);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetDatabaseInfoCapacityInvalidTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  // A persisted capacity above the maximum is rejected.
  EXPECT_EQ(
      OH_Rdb_Execute(dataBase.rdbStore_,
                     "INSERT OR REPLACE INTO databaseInfo VALUES (0, 200);"),
      0);
  dataBase.GetDatabaseInfo();
  EXPECT_EQ(dataBase.capacityInByte_, 30 * BYTE_PER_MB);
}

TEST_F(OhosWebSnapshotDataBaseTest, GetDatabaseInfoValidTest) {
  OhosWebSnapshotDataBase& dataBase = OhosWebSnapshotDataBase::GetInstance();

  EXPECT_EQ(dataBase.SetBlanklessLoadingCacheCapacity(30), 30);
  EXPECT_EQ(
      OH_Rdb_Execute(dataBase.rdbStore_,
                     "INSERT OR REPLACE INTO databaseInfo VALUES (0, 50);"),
      0);
  dataBase.GetDatabaseInfo();
  EXPECT_EQ(dataBase.capacityInByte_, 50 * BYTE_PER_MB);
}

// The singleton is opened with a hand-made store in
// OhosWebSnapshotDataBaseTest so the constructor path never runs there. These
// cases construct real OhosWebSnapshotDataBase instances; the AbilityRuntime
// answers come from the stubs owned by
// ohos_web_nweb_stats_adapter_unittest.cc in the same binary.
class OhosWebSnapshotDataBaseCtorTest : public testing::Test {
 public:
  void SetUp() override {
    ASSERT_TRUE(temp_dir_.CreateUniqueTempDir());
    nweb_stats_ut::g_cache_root = temp_dir_.GetPath().value();
    nweb_stats_ut::g_stage = nweb_stats_ut::AbilityRuntimeStage::kOk;
    ASSERT_TRUE(base::CreateDirectory(
        base::FilePath(temp_dir_.GetPath().value() + "/web")));
  }

  void TearDown() override {
    nweb_stats_ut::g_stage = nweb_stats_ut::AbilityRuntimeStage::kOk;
    nweb_stats_ut::g_cache_root.clear();
  }

 protected:
  base::ScopedTempDir temp_dir_;
};

TEST_F(OhosWebSnapshotDataBaseCtorTest, ConstructorSuccessTest) {
  OhosWebSnapshotDataBase dataBase;
  EXPECT_NE(dataBase.rdbStore_, nullptr);
  EXPECT_EQ(dataBase.GetCapacityInByte(), 30 * BYTE_PER_MB);
  EXPECT_EQ(dataBase.GetSnapshotDataItem(1).lcpTime, INT32_MAX);
}

TEST_F(OhosWebSnapshotDataBaseCtorTest, ConstructorCacheDirFailureTest) {
  nweb_stats_ut::g_stage = nweb_stats_ut::AbilityRuntimeStage::kCacheDirError;
  OhosWebSnapshotDataBase dataBase;
  EXPECT_EQ(dataBase.rdbStore_, nullptr);
}

TEST_F(OhosWebSnapshotDataBaseCtorTest, ConstructorMissingWebDirFailureTest) {
  ASSERT_TRUE(base::DeletePathRecursively(
      base::FilePath(temp_dir_.GetPath().value() + "/web")));
  OhosWebSnapshotDataBase dataBase;
  EXPECT_EQ(dataBase.rdbStore_, nullptr);
}

TEST_F(OhosWebSnapshotDataBaseCtorTest, ConstructorBundleNameFailureTest) {
  nweb_stats_ut::g_stage = nweb_stats_ut::AbilityRuntimeStage::kBundleNameError;
  OhosWebSnapshotDataBase dataBase;
  EXPECT_EQ(dataBase.rdbStore_, nullptr);
}

TEST_F(OhosWebSnapshotDataBaseCtorTest, ConstructorAreaModeFailureTest) {
  nweb_stats_ut::g_stage = nweb_stats_ut::AbilityRuntimeStage::kAreaModeError;
  OhosWebSnapshotDataBase dataBase;
  EXPECT_EQ(dataBase.rdbStore_, nullptr);
}
}  // namespace OHOS::NWeb
