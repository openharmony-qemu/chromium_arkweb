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

#ifndef BASE_FUNCTIONAL_PAC_INVOKE_FUNC_H_
#define BASE_FUNCTIONAL_PAC_INVOKE_FUNC_H_

#include <cstdint>
#include <type_traits>

#include "base/base_export.h"
#include "base/compiler_specific.h"
#include "build/build_config.h"
#include "arkweb/build/features/features.h"

#if BUILDFLAG(ARKWEB_ENABLE_PAC)

namespace base::internal {

// Type trait: true if T is a plain C function pointer (e.g., R (*)(Args...)).
// Used to determine whether PAC signing/authenticating the functor_ in BindState
// and Invoker is needed.
template <typename T>
inline constexpr bool is_c_function_pointer_v =
    std::is_pointer_v<T> && std::is_function_v<std::remove_pointer_t<T>>;

// PAC sign/auth helpers for BindStateBase function pointer fields.
//
// Uses HINT-space instructions (PACIA1716/AUTIA1716) which execute as NOP on
// pre-ARMv8.3 hardware, enabling a single universal binary. The modifier is
// the address of the storage field (address discrimination), binding each
// signed pointer to its slot.
//
// On ARMv8.3+: failed authentication corrupts the high bits of the pointer,
// and the subsequent plain BLR faults — this is the CFI property.
// On ARMv8.2-: instructions are NOPs; pointers pass through unchanged with
// no protection but no breakage.

#if defined(ARCH_CPU_ARM64)

// Signs a function pointer with key A (instruction), using `modifier` (the
// storage field address) as context. Returns a value whose high bits hold the
// PAC; store this value, never the raw pointer.
ALWAYS_INLINE uintptr_t PacInvokeFunc(uintptr_t raw,
                                             const void* modifier) {
  register uintptr_t x16 asm("x16") = reinterpret_cast<uintptr_t>(modifier);
  register uintptr_t x17 asm("x17") = raw;
  asm volatile("pacia1716" : "+r"(x17) : "r"(x16) : "memory");
  return x17;
}

// Authenticates a signed function pointer. On v8.3+, a forged pointer becomes
// high-bit-corrupted and will fault at the subsequent indirect call. On v8.2-,
// this is a NOP and the pointer passes through unchanged.
ALWAYS_INLINE uintptr_t AuthInvokeFunc(uintptr_t signed_ptr,
                                              const void* modifier) {
  register uintptr_t x16 asm("x16") = reinterpret_cast<uintptr_t>(modifier);
  register uintptr_t x17 asm("x17") = signed_ptr;
  asm volatile("autia1716" : "+r"(x17) : "r"(x16) : "memory");
  return x17;
}

#else  // !ARCH_CPU_ARM64

ALWAYS_INLINE uintptr_t PacInvokeFunc(uintptr_t raw, const void*) {
  return raw;
}
ALWAYS_INLINE uintptr_t AuthInvokeFunc(uintptr_t signed_ptr,
                                              const void*) {
  return signed_ptr;
}

#endif  // ARCH_CPU_ARM64

}  // namespace base::internal

#endif  // BUILDFLAG(ARKWEB_ENABLE_PAC)

#endif  // BASE_FUNCTIONAL_PAC_INVOKE_FUNC_H_
