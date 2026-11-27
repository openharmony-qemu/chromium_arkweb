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

#include "window_adapter_impl.h"

#include <cstdarg>
#include <native_window/external_window.h>
#include <native_buffer/native_buffer.h>
#include "arkweb/ohos_nweb/src/nweb_hilog.h"
#include "arkweb/build/features/features.h"
#include "base/containers/span.h"
#include "base/hash/hash.h"


namespace OHOS::NWeb {

#if BUILDFLAG(ARKWEB_PIP)
uint32_t PipWindowTag(const void* window) {
  return static_cast<uint32_t>(base::FastHash(base::byte_span_from_ref(window)));
}
#endif  // BUILDFLAG(ARKWEB_PIP)

WindowAdapterNdkImpl& WindowAdapterNdkImpl::GetInstance()
{
    static WindowAdapterNdkImpl instance;
    return instance;
}

NWebNativeWindow WindowAdapterNdkImpl::CreateNativeWindowFromSurface(void* pSurface)
{
    WVLOG_D("CreateNativeWindowFromSurface");
    OHNativeWindow* window = OH_NativeWindow_CreateNativeWindow(pSurface);
    if (!window) {
        return nullptr;
    }
    int32_t usage = NATIVEBUFFER_USAGE_MEM_DMA;
    int32_t ret = OH_NativeWindow_NativeWindowHandleOpt(window, SET_USAGE, usage);
    if (ret != 0) {
        WVLOG_E("CreateNativeWindowFromSurface OH_NativeWindow set usage failed.");
    }
    return reinterpret_cast<NWebNativeWindow>(window);
}

void WindowAdapterNdkImpl::DestroyNativeWindow(NWebNativeWindow window)
{
    WVLOG_D("DestroyWindow");
    OH_NativeWindow_DestroyNativeWindow(reinterpret_cast<OHNativeWindow*>(window));
}

int32_t WindowAdapterNdkImpl::NativeWindowSetBufferGeometry(NWebNativeWindow window, int32_t width, int32_t height)
{
#if BUILDFLAG(ARKWEB_PIP)
    // The PIP window belongs to the application, so the geometry it holds is
    // the only trace of a relayout that replaced the size we set. Read it back
    // before overwriting it.
    int32_t prev_width = 0;
    int32_t prev_height = 0;
    OH_NativeWindow_NativeWindowHandleOpt(reinterpret_cast<OHNativeWindow*>(window),
        GET_BUFFER_GEOMETRY, &prev_width, &prev_height);
    int32_t set_ret = OH_NativeWindow_NativeWindowHandleOpt(reinterpret_cast<OHNativeWindow*>(window),
        SET_BUFFER_GEOMETRY, width, height);
    WVLOG_I("[NativeWindowSize] queue prev=%{public}dx%{public}d -> %{public}dx%{public}d "
            "window=0x%{public}x ret=%{public}d",
            prev_width, prev_height, width, height, PipWindowTag(window),
            set_ret);
    return set_ret;
#else
    WVLOG_D("NativeWindowSetBufferGeometry %{public}d * %{public}d", width, height);
    return OH_NativeWindow_NativeWindowHandleOpt(reinterpret_cast<OHNativeWindow*>(window),
        SET_BUFFER_GEOMETRY, width, height);
#endif  // BUILDFLAG(ARKWEB_PIP)
}

#if BUILDFLAG(ARKWEB_PIP)
int32_t WindowAdapterNdkImpl::NativeWindowGetBufferGeometryProbe(NWebNativeWindow window,
                                                                  int32_t* height, int32_t* width)
{
    if (window == nullptr || height == nullptr || width == nullptr) {
        return -1;
    }
    return OH_NativeWindow_NativeWindowHandleOpt(reinterpret_cast<OHNativeWindow*>(window),
        GET_BUFFER_GEOMETRY, height, width);
}
#endif  // BUILDFLAG(ARKWEB_PIP)

void WindowAdapterNdkImpl::NativeWindowSurfaceCleanCache(NWebNativeWindow window) {}

void WindowAdapterNdkImpl::NativeWindowSurfaceCleanCacheWithPara(NWebNativeWindow window, bool cleanAll)
{
    WVLOG_D("[adapter mock] WindowAdapterNdkImpl::NativeWindowSurfaceCleanCacheWithPara");
}

void WindowAdapterNdkImpl::SetTransformHint(uint32_t rotation, NWebNativeWindow window)
{
    WVLOG_D("[adapter mock] WindowAdapterNdkImpl::SetTransformHint");
}

void WindowAdapterNdkImpl::AddNativeWindowRef(NWebNativeWindow window)
{
    int32_t ret = OH_NativeWindow_NativeObjectReference(reinterpret_cast<OHNativeWindow*>(window));
    if (ret != 0) {
        WVLOG_E("add window reference failed.");
    }
}

void WindowAdapterNdkImpl::NativeWindowUnRef(NWebNativeWindow window)
{
    int32_t ret = OH_NativeWindow_NativeObjectUnreference(reinterpret_cast<OHNativeWindow*>(window));
    if (ret != 0) {
        WVLOG_E("cancel window reference failed.");
    }
}

int WindowAdapterNdkImpl::GetNativeWindowRequestBuffer(NWebNativeWindow window,
    OHNativeWindowBuffer **buffer, int *fenceFd)
{
    int32_t ret = OH_NativeWindow_NativeWindowRequestBuffer(reinterpret_cast<OHNativeWindow*>(window),
      buffer, fenceFd);
    if (ret != 0) {
        WVLOG_E("OH_NativeWindow request buffer failed.");
    }
    return ret;
}

int WindowAdapterNdkImpl::GetNativeWindowAbortBuffer(NWebNativeWindow window, OHNativeWindowBuffer *buffer)
{
    int32_t ret = OH_NativeWindow_NativeWindowAbortBuffer(reinterpret_cast<OHNativeWindow*>(window), buffer);
    if (ret != 0) {
        WVLOG_E("OH_NativeWindow abort buffer failed.");
    }
    return ret;
}

int WindowAdapterNdkImpl::GetNativeWindowQueueSize(NWebNativeWindow window)
{
    int bufferQueueSize = 0;
    int32_t ret = OH_NativeWindow_NativeWindowHandleOpt(reinterpret_cast<OHNativeWindow*>(window),
        GET_BUFFERQUEUE_SIZE, &bufferQueueSize);
    if (ret != 0) {
        WVLOG_E("OH_NativeWindow get buffer queue size failed.");
        return 0;
    }
    return bufferQueueSize;
}

void WindowAdapterNdkImpl::SetWindowNodeIdAndRSHandle(void* native_window, uint64_t node_id, uint64_t handle)
{
    WVLOG_D("[adapter mock] SetWindowNodeIdAndRSHandle");
}

} // namespace OHOS::NWeb
