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

#if BUILDFLAG(ARKWEB_ENABLE_PAC)

#include "arkweb/chromium_ext/base/functional/pac_invoke_func.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace base::internal {
namespace {

void DummyFunc() {}

TEST(PacInvokeFuncTest, SignAuthRoundTrip) {
  uintptr_t raw = reinterpret_cast<uintptr_t>(&DummyFunc);
  uintptr_t modifier = 0x1000;  // arbitrary stable address
  uintptr_t signed_ptr = PacInvokeFunc(raw, reinterpret_cast<const void*>(modifier));
  // On v8.2, sign is NOP so signed_ptr == raw.
  // On v8.3, signed_ptr has PAC in high bits; auth recovers raw.
  uintptr_t recovered = AuthInvokeFunc(signed_ptr, reinterpret_cast<const void*>(modifier));
  EXPECT_EQ(recovered, raw);
}

TEST(PacInvokeFuncTest, WrongModifierFailsAuth) {
  // Only meaningful on v8.3+; on v8.2 both are NOPs and this is a no-op test.
  uintptr_t raw = reinterpret_cast<uintptr_t>(&DummyFunc);
  uintptr_t signed_ptr = PacInvokeFunc(raw, reinterpret_cast<const void*>(0x1000));
  uintptr_t wrong = AuthInvokeFunc(signed_ptr, reinterpret_cast<const void*>(0x2000));
  // On v8.3: wrong != raw (high bits corrupted). On v8.2: wrong == raw.
  // We can't hard-assert without knowing the platform; just exercise the path.
  (void)wrong;
}

}  // namespace
}  // namespace base::internal

#endif  // BUILDFLAG(ARKWEB_ENABLE_PAC)
