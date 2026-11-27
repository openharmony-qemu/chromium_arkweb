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

#ifndef NWEB_DEVICE_PERMISSION_HANDLER_DELEGATE_H
#define NWEB_DEVICE_PERMISSION_HANDLER_DELEGATE_H

#include <memory>
#include <string>
#include <vector>

#include "cef/include/base/cef_ref_counted.h"
#include "cef/include/cef_base.h"
#include "nweb_device_permission_delegate.h"
#include "services/device/public/mojom/usb_device.mojom.h"

namespace OHOS::NWeb {
class NWebDevicePermissionHandlerDelegate;
}  // namespace OHOS::NWeb

// Per-request wrapper resolved by the application's Select()/Cancel().
struct NWebDevicePermissionRequestCallbackWrapper {
  bool answered = false;
  // Delegate that created this wrapper (routes Select/Cancel back).
  OHOS::NWeb::NWebDevicePermissionHandlerDelegate* delegate = nullptr;
  // Request id of this picker; lets Cancel unregister only its own request
  // when a newer picker has already replaced it.
  std::string request_id;

  // Type-erased blink::mojom::WebUsbService::GetPermissionCallback + deleter.
  void* mojo_callback = nullptr;
  void (*mojo_callback_deleter)(void*) = nullptr;

  // True when the app answered before mojo_callback was stored; the result
  // is stashed in pending_device (null means Cancel) and resolved by
  // RunChooser.
  bool pending_answer = false;
  device::mojom::UsbDeviceInfoPtr pending_device;

  // Invoked by Select() to grant the device in the chooser delegate.
  void (*granted_callback)(const char* guid, int32_t nweb_id,
                           void* context) = nullptr;
  void* granted_callback_context = nullptr;
  int32_t nweb_id = -1;

  NWebDevicePermissionRequestCallbackWrapper() = default;
  ~NWebDevicePermissionRequestCallbackWrapper();
};

// Returns the handler delegate for |nweb_id|, or nullptr.
OHOS::NWeb::NWebDevicePermissionHandlerDelegate*
GetDevicePermissionHandlerDelegateForNWeb(int32_t nweb_id);

// Returns the IDs of all live NWeb instances.
std::vector<int32_t> GetAllNWebIds();

namespace OHOS::NWeb {

// Holds the listener registered by the webview layer and exposes the
// OnDevicePicker/notify entry points invoked by the kernel chooser code.
class NWebDevicePermissionHandlerDelegate
    : public CefBaseRefCounted {
 public:
  NWebDevicePermissionHandlerDelegate() = default;
  ~NWebDevicePermissionHandlerDelegate() = default;

  void SetDevicePermissionDelegate(
      std::shared_ptr<NWebDevicePermissionDelegate> delegate);

  // Called when a webpage invokes requestDevice(); returns the wrapper the
  // caller retains for storing the Mojo callback.
  ::NWebDevicePermissionRequestCallbackWrapper* OnDevicePicker(
      int32_t nweb_id,
      const std::string& request_id,
      const OHOS::NWeb::NWebDevicePermissionRequestBase& request_info,
      const std::vector<OHOS::NWeb::NWebDevicePermissionDeviceIdentifier>& devices);
  void Select(::NWebDevicePermissionRequestCallbackWrapper* wrapper,
              const OHOS::NWeb::NWebDevicePermissionDeviceIdentifier& device);
  void Cancel(::NWebDevicePermissionRequestCallbackWrapper* wrapper);
  struct PermissionRevokedParams {
    int32_t nweb_id = -1;
    std::string origin;
    std::string device_guid;
    bool is_incognito = false;
    int32_t vendor_id = 0;
    int32_t product_id = 0;
  };

  // Forwarders to NWebDevicePermissionDelegate.
  void NotifyPermissionRevoked(const PermissionRevokedParams& params);
  void NotifyDeviceListUpdated(
      int32_t nweb_id,
      const OHOS::NWeb::NWebDeviceListUpdateEvent& event);
  // The application answers via callback->OnReply(config).
  void NotifyQueryDevicePermission(
      int32_t nweb_id,
      std::shared_ptr<NWebPermissionOriginsResultCallback> callback);

 private:
  std::shared_ptr<NWebDevicePermissionDelegate> device_permission_delegate_ = nullptr;

  IMPLEMENT_REFCOUNTING(NWebDevicePermissionHandlerDelegate);
};

}  // namespace OHOS::NWeb

#endif  // NWEB_DEVICE_PERMISSION_HANDLER_DELEGATE_H
