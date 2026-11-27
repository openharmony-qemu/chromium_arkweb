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

#include "components/storage_monitor/storage_monitor.h"
#include "gtest/gtest.h"

extern "C" __attribute__((weak)) int __llvm_profile_write_file(void);

class StorageMonitorTest : public testing::Test{

};
namespace storage_monitor {
TEST_F(StorageMonitorTest,CreateInternal){
    StorageMonitor::Create();
    StorageMonitor* storageMonitor = StorageMonitor::GetInstance();
    if (__llvm_profile_write_file) {
      __llvm_profile_write_file();
    }
}

// Coverage-instrumented builds normally flush the LLVM counters from an
// atexit handler in the profile runtime, but the test process exit path
// does not run it. A global test environment dumps the whole accumulated
// counter state once every test has finished, regardless of the order in
// which the suites run. The weak symbol is null (and this a no-op) in
// non-instrumented builds.
extern "C" __attribute__((weak)) int __llvm_profile_write_file(void);
namespace {
class CoverageFlushEnvironment : public testing::Environment {
 public:
  void TearDown() override {
    if (__llvm_profile_write_file) {
      __llvm_profile_write_file();
    }
  }
};

// Static initialization runs before main(), so the environment is
// registered before RUN_ALL_TESTS() and TearDown() runs after every test.
const bool kCoverageFlushRegistered = [] {
  testing::AddGlobalTestEnvironment(new CoverageFlushEnvironment);
  return true;
}();
}  // namespace
}  // namespace storage_monitor