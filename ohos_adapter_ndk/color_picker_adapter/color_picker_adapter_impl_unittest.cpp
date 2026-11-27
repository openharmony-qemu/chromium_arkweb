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

#include <dlfcn.h>
#include <string>

#include "gtest/gtest.h"
#define private public
#include "color_picker_adapter_impl.h"
#undef private
#include "arkweb/ohos_nweb/src/nweb_hilog.h"

using namespace testing;

using namespace OHOS::NWeb;

namespace OHOS::NWeb {

// Mirror of HMS_GCP_PickedColorInfo defined in
// color_picker_adapter_impl.cpp. Layout must stay identical so the
// by-value call below matches the real signature.
typedef struct {
  int32_t red;
  int32_t green;
  int32_t blue;
  int32_t alpha;
} HMS_GCP_Color;

typedef struct {
  HMS_GCP_Color color;
  int32_t colorSpace;
  int64_t timestamp;
} HMS_GCP_PickedColorInfo;

// ColorPickerNotify has external linkage in the adapter source file.
void ColorPickerNotify(void* user_data,
                       HMS_GCP_PickedColorInfo color_info,
                       const int32_t code);

}  // namespace OHOS::NWeb

namespace {

// Open a real library handle that is always available on the target.
// The color picker NDK symbols are never exported from it, so dlsym
// takes the not-found path without crashing on an invalid handle.
void* OpenRealLibraryHandle() {
  return dlopen("libc.so", RTLD_LAZY);
}

HMS_GCP_PickedColorInfo MakeColorInfo(int32_t red,
                                          int32_t green,
                                          int32_t blue,
                                          int32_t alpha) {
  HMS_GCP_PickedColorInfo info = {};
  info.color.red = red;
  info.color.green = green;
  info.color.blue = blue;
  info.color.alpha = alpha;
  info.colorSpace = 4;  // HMS_GCP_SRGB
  info.timestamp = 12345;
  return info;
}

}  // namespace

class ColorPickerAdapterImplTest : public ::testing::Test {
 protected:
  void SetUp() override {}

  void TearDown() override {}
};

/**
 * @tc.name: StartColorPicker_WhenLibNullptr
 * @tc.number: ColorPickerAdapterImplTest_001
 * @tc.desc: StartColorPicker notifies failure when the library is missing
 */
TEST_F(ColorPickerAdapterImplTest, StartColorPicker_WhenLibNullptr) {
  ColorPickerAdapterImpl impl;
  impl.library_handle_ = nullptr;
  ColorPickerCallback color_picker_callback = [](bool success, uint32_t color) {
    EXPECT_EQ(success, false);
    EXPECT_EQ(color, 0u);
  };
  impl.StartColorPicker(0, 0, color_picker_callback);
  EXPECT_EQ(impl.callback_index_, static_cast<size_t>(0));
}

/**
 * @tc.name: StartColorPickerWithColorValue_WhenLibNullptr
 * @tc.number: ColorPickerAdapterImplTest_002
 * @tc.desc: StartColorPickerWithColorValue notifies failure when the
 *           library is missing
 */
TEST_F(ColorPickerAdapterImplTest,
       StartColorPickerWithColorValue_WhenLibNullptr) {
  ColorPickerAdapterImpl impl;
  impl.library_handle_ = nullptr;
  ColorPickerCallback color_picker_callback = [](bool success, uint32_t color) {
    EXPECT_EQ(success, false);
    EXPECT_EQ(color, 0u);
  };
  impl.StartColorPickerWithColorValue(0, 0, color_picker_callback);
  EXPECT_EQ(impl.callback_index_, static_cast<size_t>(0));
}

/**
 * @tc.name: StartColorPicker_DlsymFail
 * @tc.number: ColorPickerAdapterImplTest_003
 * @tc.desc: StartColorPicker takes the failure path when dlsym cannot find
 *           the entry symbol in a valid handle. A real library handle is
 *           used, fake pointers would crash dlsym on musl.
 */
TEST_F(ColorPickerAdapterImplTest, StartColorPicker_DlsymFail) {
  ColorPickerAdapterImpl impl;
  void* real_handle = OpenRealLibraryHandle();
  if (real_handle == nullptr) {
    GTEST_SKIP() << "libc.so unavailable in this environment";
  }
  impl.library_handle_ = real_handle;
  ColorPickerCallback color_picker_callback = [](bool success, uint32_t color) {
    EXPECT_EQ(success, false);
    EXPECT_EQ(color, 0u);
  };
  impl.StartColorPicker(0, 0, color_picker_callback);
  EXPECT_EQ(impl.callback_index_, static_cast<size_t>(0));
  dlclose(real_handle);
  impl.library_handle_ = nullptr;
}

/**
 * @tc.name: StartColorPickerWithColorValue_DlsymFail
 * @tc.number: ColorPickerAdapterImplTest_004
 * @tc.desc: StartColorPickerWithColorValue takes the failure path when
 *           dlsym cannot find the entry symbol in a valid handle
 */
TEST_F(ColorPickerAdapterImplTest,
       StartColorPickerWithColorValue_DlsymFail) {
  ColorPickerAdapterImpl impl;
  void* real_handle = OpenRealLibraryHandle();
  if (real_handle == nullptr) {
    GTEST_SKIP() << "libc.so unavailable in this environment";
  }
  impl.library_handle_ = real_handle;
  ColorPickerCallback color_picker_callback = [](bool success, uint32_t color) {
    EXPECT_EQ(success, false);
    EXPECT_EQ(color, 0u);
  };
  impl.StartColorPickerWithColorValue(0, 0, color_picker_callback);
  EXPECT_EQ(impl.callback_index_, static_cast<size_t>(0));
  dlclose(real_handle);
  impl.library_handle_ = nullptr;
}

/**
 * @tc.name: StartColorPicker_WhenNormal
 * @tc.number: ColorPickerAdapterImplTest_005
 * @tc.desc: StartColorPicker registers the callback and runs the notify
 *           shortcut when the color picker library is present
 */
TEST_F(ColorPickerAdapterImplTest, StartColorPicker_WhenNormal) {
  ColorPickerAdapterImpl impl;
  if (impl.library_handle_ == nullptr) {
    GTEST_SKIP() << "libcolorpicker_ndk.z.so not present in this sandbox";
  }
  size_t size_before =
      ColorPickerAdapterImpl::callback_wrapper_.Size();
  ColorPickerCallback color_picker_callback = [](bool success, uint32_t color) {
    EXPECT_EQ(success, true);
  };
  impl.StartColorPicker(0, 0, color_picker_callback);
  EXPECT_GT(impl.callback_index_, static_cast<size_t>(0));
  EXPECT_EQ(ColorPickerAdapterImpl::callback_wrapper_.Size(), size_before);
}

/**
 * @tc.name: StartColorPickerWithColorValue_WhenNormal
 * @tc.number: ColorPickerAdapterImplTest_006
 * @tc.desc: StartColorPickerWithColorValue registers the callback and runs
 *           the notify shortcut when the library is present
 */
TEST_F(ColorPickerAdapterImplTest,
       StartColorPickerWithColorValue_WhenNormal) {
  ColorPickerAdapterImpl impl;
  if (impl.library_handle_ == nullptr) {
    GTEST_SKIP() << "libcolorpicker_ndk.z.so not present in this sandbox";
  }
  size_t size_before =
      ColorPickerAdapterImpl::callback_wrapper_.Size();
  ColorPickerCallback color_picker_callback = [](bool success, uint32_t color) {
    EXPECT_EQ(success, true);
  };
  impl.StartColorPickerWithColorValue(0, 0, color_picker_callback);
  EXPECT_GT(impl.callback_index_, static_cast<size_t>(0));
  EXPECT_EQ(ColorPickerAdapterImpl::callback_wrapper_.Size(), size_before);
}

/**
 * @tc.name: Destructor_HandleNull_NoOp
 * @tc.number: ColorPickerAdapterImplTest_007
 * @tc.desc: The destructor is a no-op when the library handle is null
 */
TEST_F(ColorPickerAdapterImplTest, Destructor_HandleNull_NoOp) {
  ColorPickerAdapterImpl* impl = new ColorPickerAdapterImpl();
  impl->library_handle_ = nullptr;
  delete impl;
  SUCCEED();
}

/**
 * @tc.name: Destructor_HandleValid_Dlclose
 * @tc.number: ColorPickerAdapterImplTest_008
 * @tc.desc: The destructor closes a valid real handle. A real dlopen handle
 *           is used, dlclose on a fake pointer would crash on musl.
 */
TEST_F(ColorPickerAdapterImplTest, Destructor_HandleValid_Dlclose) {
  ColorPickerAdapterImpl* impl = new ColorPickerAdapterImpl();
  void* real_handle = OpenRealLibraryHandle();
  if (real_handle == nullptr) {
    delete impl;
    GTEST_SKIP() << "libc.so unavailable in this environment";
  }
  impl->library_handle_ = real_handle;
  delete impl;
  SUCCEED();
}

/**
 * @tc.name: ColorPickerNotify_UserDataNull
 * @tc.number: ColorPickerAdapterImplTest_009
 * @tc.desc: ColorPickerNotify returns early when user_data is null and
 *           leaves the callback map untouched
 */
TEST_F(ColorPickerAdapterImplTest, ColorPickerNotify_UserDataNull) {
  size_t size_before =
      ColorPickerAdapterImpl::callback_wrapper_.Size();
  HMS_GCP_PickedColorInfo info = MakeColorInfo(0x11, 0x22, 0x33, 0x44);
  ColorPickerNotify(nullptr, info, 0);
  EXPECT_EQ(ColorPickerAdapterImpl::callback_wrapper_.Size(), size_before);
}

/**
 * @tc.name: ColorPickerNotify_CallbackMissing
 * @tc.number: ColorPickerAdapterImplTest_010
 * @tc.desc: ColorPickerNotify only clears the entry when the callback is
 *           absent, skipping the invocation without crashing
 */
TEST_F(ColorPickerAdapterImplTest, ColorPickerNotify_CallbackMissing) {
  size_t bogus_index = 0x7fffffff;
  EXPECT_EQ(ColorPickerAdapterImpl::callback_wrapper_.GetCallback(
                bogus_index),
            nullptr);
  HMS_GCP_PickedColorInfo info = MakeColorInfo(0x11, 0x22, 0x33, 0x44);
  ColorPickerNotify(reinterpret_cast<void*>(bogus_index), info, 0);
  SUCCEED();
}

/**
 * @tc.name: ColorPickerNotify_SuccessCode
 * @tc.number: ColorPickerAdapterImplTest_011
 * @tc.desc: ColorPickerNotify invokes the callback with success true and
 *           packs the RGBA channels into one value
 */
TEST_F(ColorPickerAdapterImplTest, ColorPickerNotify_SuccessCode) {
  uint32_t seen_color = 0;
  bool seen_success = false;
  auto callback = std::make_shared<ColorPickerCallback>(
      [&seen_success, &seen_color](bool success, uint32_t color) {
        seen_success = success;
        seen_color = color;
      });
  size_t index =
      ColorPickerAdapterImpl::callback_wrapper_.AddCallback(callback);
  HMS_GCP_PickedColorInfo info = MakeColorInfo(0x11, 0x22, 0x33, 0x44);
  ColorPickerNotify(reinterpret_cast<void*>(index), info, 0);
  EXPECT_TRUE(seen_success);
  EXPECT_EQ(seen_color, 0x44112233u);
  EXPECT_EQ(ColorPickerAdapterImpl::callback_wrapper_.GetCallback(index),
            nullptr);
}

/**
 * @tc.name: ColorPickerNotify_FailureCode
 * @tc.number: ColorPickerAdapterImplTest_012
 * @tc.desc: ColorPickerNotify reports success false for a non-zero code
 */
TEST_F(ColorPickerAdapterImplTest, ColorPickerNotify_FailureCode) {
  bool seen_success = true;
  auto callback = std::make_shared<ColorPickerCallback>(
      [&seen_success](bool success, uint32_t color) {
        seen_success = success;
      });
  size_t index =
      ColorPickerAdapterImpl::callback_wrapper_.AddCallback(callback);
  HMS_GCP_PickedColorInfo info = MakeColorInfo(0, 0, 0, 0);
  ColorPickerNotify(reinterpret_cast<void*>(index), info, -1);
  EXPECT_FALSE(seen_success);
  EXPECT_EQ(ColorPickerAdapterImpl::callback_wrapper_.GetCallback(index),
            nullptr);
}
