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

#include "arkweb/build/features/features.h"

#if BUILDFLAG(ARKWEB_SCROLLBAR)

#include <memory>
#include <string>

#include "base/feature_list.h"
#include "base/memory/read_only_shared_memory_region.h"
#include "base/metrics/field_trial.h"
#include "base/metrics/persistent_memory_allocator.h"
#include "base/test/scoped_feature_list.h"
#include "testing/gtest/include/gtest/gtest.h"

#include "arkweb/chromium_ext/base/feature_list_utils.h"

namespace base {

namespace {
// Helper type to exhaust a PersistentMemoryAllocator in tests. New<T>
// requires a kPersistentTypeId member, and records allocated with a type
// id other than FeatureEntry's are skipped by the FeatureEntry iterator.
struct FillType {
  static constexpr uint32_t kPersistentTypeId = 0x4E455355;
};
}  // namespace

class FeatureListUtilsTest : public testing::Test {
 public:
  FeatureListUtilsTest() = default;
  ~FeatureListUtilsTest() override = default;

  // Shared helper: creates a 4 KiB writable allocator for tests.
  static WritableSharedPersistentMemoryAllocator MakeAllocator() {
    base::MappedReadOnlyRegion shm =
        base::ReadOnlySharedMemoryRegion::Create(4 << 10);
    return WritableSharedPersistentMemoryAllocator(std::move(shm.mapping), 1,
                                                   "");
  }

  // Reads overrides back from the allocator through the public
  // InitFromSharedMemory path for verification.
  static std::unique_ptr<FeatureList> ReadBack(
      PersistentMemoryAllocator* allocator) {
    auto result = std::make_unique<FeatureList>();
    result->InitFromSharedMemory(allocator);
    return result;
  }
};

// Covers SetOverrideStateByFeatureName L55 false branch: name not yet in
// overrides_, a new OverrideEntry is emplaced.
TEST_F(FeatureListUtilsTest, SetOverrideStateByFeatureName_NewEntryAdded) {
  test::ScopedFeatureList scoped_feature_list;
  scoped_feature_list.InitWithFeatureList(std::make_unique<FeatureList>());

  FeatureList* global = FeatureList::GetInstance();
  ASSERT_NE(global, nullptr);

  FeatureListUtils utils(global);
  utils.SetOverrideStateByFeatureName("OverlayScrollbar",
                                      FeatureList::OVERRIDE_ENABLE_FEATURE);
  EXPECT_TRUE(global->IsFeatureOverridden("OverlayScrollbar"));
}

// Covers SetOverrideStateByFeatureName L55 true branch: name already in
// overrides_, emplace is skipped and the first entry is retained.
TEST_F(FeatureListUtilsTest,
       SetOverrideStateByFeatureName_ExistingEntryKept) {
  test::ScopedFeatureList scoped_feature_list;
  scoped_feature_list.InitWithFeatureList(std::make_unique<FeatureList>());

  FeatureList* global = FeatureList::GetInstance();
  ASSERT_NE(global, nullptr);

  FeatureListUtils utils(global);
  utils.SetOverrideStateByFeatureName("OverlayScrollbar",
                                      FeatureList::OVERRIDE_ENABLE_FEATURE);
  // Second call takes the it != end() path, no replace happens.
  utils.SetOverrideStateByFeatureName("OverlayScrollbar",
                                      FeatureList::OVERRIDE_DISABLE_FEATURE);
  EXPECT_TRUE(global->IsFeatureOverriddenFromCommandLine(
      "OverlayScrollbar", FeatureList::OVERRIDE_ENABLE_FEATURE));
  EXPECT_FALSE(global->IsFeatureOverriddenFromCommandLine(
      "OverlayScrollbar", FeatureList::OVERRIDE_DISABLE_FEATURE));
}

// Covers SetScrollbarEnable L31 false branch: no global FeatureList
// instance registered, only the error log path runs. The DCHECK inside
// SetOverrideStateByFeatureName is not reached because the guard branch
// returns early.
TEST_F(FeatureListUtilsTest, SetScrollbarEnable_NoInstance_LogsError) {
  test::ScopedFeatureList scoped_feature_list;
  scoped_feature_list.InitWithNullFeatureAndFieldTrialLists();
  ASSERT_EQ(FeatureList::GetInstance(), nullptr);

  // L31 if (FeatureList::GetInstance()) takes the else path for both
  // values of enable.
  FeatureListUtils::SetScrollbarEnable(true);
  FeatureListUtils::SetScrollbarEnable(false);
}

// Covers SetScrollbarEnable L31 true branch and both L34 outcomes: enable
// true stores OVERRIDE_DISABLE_FEATURE, enable false stores
// OVERRIDE_ENABLE_FEATURE, for both scrollbar feature names. Each call
// needs a fresh FeatureList because SetOverrideStateByFeatureName keeps
// the first entry for a name, so a second call cannot update the state.
TEST_F(FeatureListUtilsTest, SetScrollbarEnable_BothStatesApplied) {
  {
    test::ScopedFeatureList scoped_feature_list;
    scoped_feature_list.InitWithFeatureList(
        std::make_unique<FeatureList>());

    FeatureList* global = FeatureList::GetInstance();
    ASSERT_NE(global, nullptr);

    // L34 if (enable) true: state becomes OVERRIDE_DISABLE_FEATURE.
    FeatureListUtils::SetScrollbarEnable(true);
    EXPECT_TRUE(global->IsFeatureOverriddenFromCommandLine(
        "OverlayScrollbar", FeatureList::OVERRIDE_DISABLE_FEATURE));
    EXPECT_TRUE(global->IsFeatureOverriddenFromCommandLine(
        "ForceScrollbar", FeatureList::OVERRIDE_DISABLE_FEATURE));
    EXPECT_FALSE(global->IsFeatureOverriddenFromCommandLine(
        "OverlayScrollbar", FeatureList::OVERRIDE_ENABLE_FEATURE));
  }
  {
    test::ScopedFeatureList scoped_feature_list;
    scoped_feature_list.InitWithFeatureList(
        std::make_unique<FeatureList>());

    FeatureList* global = FeatureList::GetInstance();
    ASSERT_NE(global, nullptr);

    // L34 if (enable) false: state stays OVERRIDE_DISABLE_FEATURE's
    // initializer, OVERRIDE_ENABLE_FEATURE.
    FeatureListUtils::SetScrollbarEnable(false);
    EXPECT_TRUE(global->IsFeatureOverriddenFromCommandLine(
        "OverlayScrollbar", FeatureList::OVERRIDE_ENABLE_FEATURE));
    EXPECT_TRUE(global->IsFeatureOverriddenFromCommandLine(
        "ForceScrollbar", FeatureList::OVERRIDE_ENABLE_FEATURE));
    EXPECT_FALSE(global->IsFeatureOverriddenFromCommandLine(
        "OverlayScrollbar", FeatureList::OVERRIDE_DISABLE_FEATURE));
  }
}

// Covers ModifyFeaturesToAllocator: L70 while loop entered and exhausted,
// L73 false branch (readable entries), L76 match true branch (Delete on
// scrollbar entries) and false branch (unrelated entry kept), then
// AddFeatureToField happy path with two matching overrides.
TEST_F(FeatureListUtilsTest, ModifyFeaturesToAllocator_ReplacesScrollbar) {
  test::ScopedFeatureList scoped_feature_list;
  scoped_feature_list.InitWithFeatureList(std::make_unique<FeatureList>());

  FeatureList* global = FeatureList::GetInstance();
  ASSERT_NE(global, nullptr);

  FeatureListUtils utils(global);
  utils.SetOverrideStateByFeatureName("OverlayScrollbar",
                                      FeatureList::OVERRIDE_ENABLE_FEATURE);
  utils.SetOverrideStateByFeatureName("ForceScrollbar",
                                      FeatureList::OVERRIDE_DISABLE_FEATURE);

  // A source list with opposite states plus an unrelated feature so the
  // L76 name-match condition exercises both outcomes in one pass.
  auto source = std::make_unique<FeatureList>();
  source->InitFromCommandLine("OverlayScrollbar,UnrelatedFeature",
                              "ForceScrollbar");
  WritableSharedPersistentMemoryAllocator allocator = MakeAllocator();
  source->AddFeaturesToAllocator(&allocator);

  utils.ModifyFeaturesToAllocator(&allocator);

  auto result = ReadBack(&allocator);
  EXPECT_TRUE(result->IsFeatureOverridden("OverlayScrollbar"));
  EXPECT_TRUE(result->IsFeatureOverridden("ForceScrollbar"));
  EXPECT_TRUE(result->IsFeatureOverridden("UnrelatedFeature"));
  EXPECT_TRUE(result->IsFeatureOverriddenFromCommandLine(
      "OverlayScrollbar", FeatureList::OVERRIDE_ENABLE_FEATURE));
  EXPECT_TRUE(result->IsFeatureOverriddenFromCommandLine(
      "ForceScrollbar", FeatureList::OVERRIDE_DISABLE_FEATURE));
  EXPECT_TRUE(result->IsFeatureOverriddenFromCommandLine(
      "UnrelatedFeature", FeatureList::OVERRIDE_ENABLE_FEATURE));
}

// Covers ModifyFeaturesToAllocator with an empty allocator: L70 loop body
// never entered, AddFeatureToField then writes the scrollbar override from
// the global list.
TEST_F(FeatureListUtilsTest,
       ModifyFeaturesToAllocator_EmptyAllocator_AddsOverrides) {
  test::ScopedFeatureList scoped_feature_list;
  scoped_feature_list.InitWithFeatureList(std::make_unique<FeatureList>());

  FeatureList* global = FeatureList::GetInstance();
  ASSERT_NE(global, nullptr);

  FeatureListUtils utils(global);
  utils.SetOverrideStateByFeatureName("OverlayScrollbar",
                                      FeatureList::OVERRIDE_ENABLE_FEATURE);

  WritableSharedPersistentMemoryAllocator allocator = MakeAllocator();
  utils.ModifyFeaturesToAllocator(&allocator);

  auto result = ReadBack(&allocator);
  EXPECT_TRUE(result->IsFeatureOverridden("OverlayScrollbar"));
  EXPECT_FALSE(result->IsFeatureOverridden("ForceScrollbar"));
}

// Covers ModifyFeaturesToAllocator with empty overrides_: AddFeatureToField
// L86 for loop condition false on an empty map, nothing written.
TEST_F(FeatureListUtilsTest,
       ModifyFeaturesToAllocator_EmptyOverrides_NothingAdded) {
  test::ScopedFeatureList scoped_feature_list;
  scoped_feature_list.InitWithFeatureList(std::make_unique<FeatureList>());

  FeatureList* global = FeatureList::GetInstance();
  ASSERT_NE(global, nullptr);

  FeatureListUtils utils(global);

  WritableSharedPersistentMemoryAllocator allocator = MakeAllocator();
  utils.ModifyFeaturesToAllocator(&allocator);

  auto result = ReadBack(&allocator);
  EXPECT_FALSE(result->IsFeatureOverridden("OverlayScrollbar"));
  EXPECT_FALSE(result->IsFeatureOverridden("ForceScrollbar"));
}

// Covers AddFeatureToField L93 true branch: override carries a field trial
// so the trial name is pickled into the entry. The trial-less entry added
// afterwards covers the false branch in the same pass.
TEST_F(FeatureListUtilsTest, AddFeatureToField_WithFieldTrial_Persisted) {
  test::ScopedFeatureList scoped_feature_list;
  scoped_feature_list.InitWithEmptyFeatureAndFieldTrialLists();

  FeatureList* global = FeatureList::GetInstance();
  ASSERT_NE(global, nullptr);

  FieldTrial* trial =
      FieldTrialList::CreateFieldTrial("ScrollbarTrial", "Enabled");
  ASSERT_NE(trial, nullptr);

  // RegisterFieldTrialOverride stores the entry with the trial attached.
  global->RegisterFieldTrialOverride(
      "OverlayScrollbar", FeatureList::OVERRIDE_ENABLE_FEATURE, trial);

  FeatureListUtils utils(global);
  utils.SetOverrideStateByFeatureName("ForceScrollbar",
                                      FeatureList::OVERRIDE_DISABLE_FEATURE);

  WritableSharedPersistentMemoryAllocator allocator = MakeAllocator();
  utils.AddFeatureToField(&allocator, "");

  auto result = ReadBack(&allocator);
  EXPECT_TRUE(result->IsFeatureOverridden("OverlayScrollbar"));
  EXPECT_TRUE(result->IsFeatureOverridden("ForceScrollbar"));
  FieldTrial* associated =
      result->GetAssociatedFieldTrialByFeatureName("OverlayScrollbar");
  ASSERT_NE(associated, nullptr);
  EXPECT_EQ(associated->trial_name(), "ScrollbarTrial");
}

// Covers AddFeatureToField L86 false branch: empty overrides_ map, the for
// loop body never runs.
TEST_F(FeatureListUtilsTest, AddFeatureToField_EmptyOverrides_Noop) {
  test::ScopedFeatureList scoped_feature_list;
  scoped_feature_list.InitWithFeatureList(std::make_unique<FeatureList>());

  FeatureList* global = FeatureList::GetInstance();
  ASSERT_NE(global, nullptr);

  FeatureListUtils utils(global);

  WritableSharedPersistentMemoryAllocator allocator = MakeAllocator();
  utils.AddFeatureToField(&allocator, "");

  auto result = ReadBack(&allocator);
  EXPECT_FALSE(result->IsFeatureOverridden("OverlayScrollbar"));
  EXPECT_FALSE(result->IsFeatureOverridden("ForceScrollbar"));
}

// Covers AddFeatureToField L99 true branch: allocator exhausted so New
// returns null and the function returns early after the error log.
TEST_F(FeatureListUtilsTest, AddFeatureToField_AllocatorExhausted_BailsOut) {
  test::ScopedFeatureList scoped_feature_list;
  scoped_feature_list.InitWithFeatureList(std::make_unique<FeatureList>());

  FeatureList* global = FeatureList::GetInstance();
  ASSERT_NE(global, nullptr);

  FeatureListUtils utils(global);
  utils.SetOverrideStateByFeatureName("OverlayScrollbar",
                                      FeatureList::OVERRIDE_ENABLE_FEATURE);

  WritableSharedPersistentMemoryAllocator allocator = MakeAllocator();
  // Exhaust the allocator down to its last free byte. Minimum-size
  // requests keep succeeding while any space for a block plus its header
  // remains. Once a 1-byte request fails, even a block header cannot fit,
  // so the larger FeatureEntry request in AddFeatureToField must also
  // fail and take the early-return branch.
  while (allocator.New<FillType>(1) != nullptr) {
  }

  // New<FeatureEntry> now returns null and the L99 branch returns early.
  utils.AddFeatureToField(&allocator, "");

  auto result = ReadBack(&allocator);
  EXPECT_FALSE(result->IsFeatureOverridden("OverlayScrollbar"));
}

}  // namespace base

#endif  // BUILDFLAG(ARKWEB_SCROLLBAR)
