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

#define private public
#include "arkweb/chromium_ext/third_party/crashpad/crashpad/util/linux/ptrace_broker_utils.h"
#undef private

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>

#include "third_party/crashpad/crashpad/util/linux/ptrace_broker.h"

class PtraceBrokerUtilsTest : public ::testing ::Test {
 public:
  void SetUp() {}
  void TearDown() {}
};

TEST_F(PtraceBrokerUtilsTest, ConvertRealtidToNstid) {
  int real_tid = gettid();
  auto broker = std::make_unique<crashpad::PtraceBroker>(123, 456, true);
  crashpad::PtraceBroker* raw_broker = broker.get();
  int ret =
      crashpad::PtraceBrokerUtils::ConvertRealtidToNstid(real_tid, nullptr);
  EXPECT_EQ(ret, real_tid);

  ret =
      crashpad::PtraceBrokerUtils::ConvertRealtidToNstid(real_tid, raw_broker);
  EXPECT_EQ(ret, real_tid);

  raw_broker->is_in_pid_ns_ = true;
  raw_broker->tid_nstid_map_[real_tid]++;
  ret =
      crashpad::PtraceBrokerUtils::ConvertRealtidToNstid(real_tid, raw_broker);
  EXPECT_EQ(ret, 1);

  int error_tid = 22;
  ret =
      crashpad::PtraceBrokerUtils::ConvertRealtidToNstid(error_tid, raw_broker);
  EXPECT_EQ(ret, error_tid);
}

// A namespace id different from the real thread id must be returned when
// the broker's map carries a translation, covering the "found" branch with
// a non-trivial mapping.
TEST_F(PtraceBrokerUtilsTest, ConvertRealtidToNstid_MappedValue) {
  int real_tid = gettid();
  int ns_tid = real_tid + 1000;
  std::unique_ptr<crashpad::PtraceBroker> broker =
      std::make_unique<crashpad::PtraceBroker>(123, 456, true);
  broker->is_in_pid_ns_ = true;
  broker->tid_nstid_map_[real_tid] = ns_tid;
  int ret = crashpad::PtraceBrokerUtils::ConvertRealtidToNstid(real_tid,
                                                               broker.get());
  EXPECT_EQ(ret, ns_tid);
}

// With the namespace flag enabled but no entry in the map, the real thread
// id must be returned unchanged (the "not found" branch with an empty map).
TEST_F(PtraceBrokerUtilsTest, ConvertRealtidToNstid_NsFlagWithoutEntry) {
  int real_tid = gettid();
  std::unique_ptr<crashpad::PtraceBroker> broker =
      std::make_unique<crashpad::PtraceBroker>(123, 456, true);
  broker->is_in_pid_ns_ = true;
  int ret = crashpad::PtraceBrokerUtils::ConvertRealtidToNstid(real_tid,
                                                               broker.get());
  EXPECT_EQ(ret, real_tid);
}

// With the namespace flag disabled, the map must not be consulted even when
// it contains a translation for the thread.
TEST_F(PtraceBrokerUtilsTest, ConvertRealtidToNstid_NsFlagDisabled) {
  int real_tid = gettid();
  std::unique_ptr<crashpad::PtraceBroker> broker =
      std::make_unique<crashpad::PtraceBroker>(123, 456, true);
  broker->is_in_pid_ns_ = false;
  broker->tid_nstid_map_[real_tid] = real_tid + 1000;
  int ret = crashpad::PtraceBrokerUtils::ConvertRealtidToNstid(real_tid,
                                                               broker.get());
  EXPECT_EQ(ret, real_tid);
}
