// Copyright (c) 2026 Huawei Device Co., Ltd. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "nweb_device_permission_handler_delegate.h"

#include <vector>

#include "base/functional/bind.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "ohos_nweb/src/nweb_hilog.h"
#include "services/device/public/mojom/usb_device.mojom.h"
#include "third_party/blink/public/mojom/usb/web_usb_service.mojom.h"

#include "cef_delegate/nweb_delegate.h"
#include "nweb_impl.h"
#include "arkweb/chromium_ext/chrome/browser/usb/arkweb_usb_delegate.h"

// The wrapper destructor lives in the global namespace to match the concrete
// struct definition in the header.
NWebDevicePermissionRequestCallbackWrapper::~NWebDevicePermissionRequestCallbackWrapper() {
  if (!answered) {
    WVLOG_W(
        "NWebDevicePermissionRequestCallbackWrapper destroyed without being "
        "answered");
    // If there is a pending Mojo callback that was never resolved, delete it.
    // The Mojo pipe will be closed and the renderer will receive a
    // disconnect / default response (nullptr for GetPermission).
    if (mojo_callback && mojo_callback_deleter) {
      mojo_callback_deleter(mojo_callback);
      mojo_callback = nullptr;
      mojo_callback_deleter = nullptr;
    }
  }
}

namespace OHOS::NWeb {

namespace {
// Placeholder USB version reported for the minimal UsbDeviceInfo built from a
// picker selection; only the guid is meaningful downstream.
constexpr uint8_t kUsbVersionMajor = 2;
constexpr uint8_t kUsbVersionMinor = 0;
constexpr uint8_t kUsbVersionSubminor = 0;

// Builds a minimal UsbDeviceInfo from the selected device; only the guid is
// meaningful downstream.
device::mojom::UsbDeviceInfoPtr BuildUsbDeviceInfo(
    const NWebDevicePermissionDeviceIdentifier& device) {
  auto info = device::mojom::UsbDeviceInfo::New();
  info->guid = device.device_key;
  info->vendor_id = static_cast<uint16_t>(device.vendor_id);
  info->product_id = static_cast<uint16_t>(device.product_id);
  info->usb_version_major = kUsbVersionMajor;
  info->usb_version_minor = kUsbVersionMinor;
  info->usb_version_subminor = kUsbVersionSubminor;
  return info;
}

class DevicePermissionResultCallbackImpl
    : public NWebDevicePermissionResultCallback {
 public:
  explicit DevicePermissionResultCallbackImpl(
      NWebDevicePermissionHandlerDelegate* delegate,
      ::NWebDevicePermissionRequestCallbackWrapper* wrapper)
      : delegate_(delegate), wrapper_(wrapper) {}
  ~DevicePermissionResultCallbackImpl() override = default;

  void OnSelect(const NWebDevicePermissionDeviceIdentifier& device) override {
    if (!delegate_ || !wrapper_) {
      WVLOG_E("DevicePermissionResultCallbackImpl::OnSelect null delegate or wrapper");
      return;
    }
    delegate_->Select(wrapper_, device);
  }

  void OnCancel() override {
    if (!delegate_ || !wrapper_) {
      WVLOG_E("DevicePermissionResultCallbackImpl::OnCancel null delegate or wrapper");
      return;
    }
    delegate_->Cancel(wrapper_);
  }

 private:
  NWebDevicePermissionHandlerDelegate* delegate_ = nullptr;
  ::NWebDevicePermissionRequestCallbackWrapper* wrapper_ = nullptr;
};
}  // namespace

void NWebDevicePermissionHandlerDelegate::SetDevicePermissionDelegate(
    std::shared_ptr<NWebDevicePermissionDelegate> delegate) {
  device_permission_delegate_ = std::move(delegate);
}

::NWebDevicePermissionRequestCallbackWrapper*
NWebDevicePermissionHandlerDelegate::OnDevicePicker(
    int32_t nweb_id,
    const std::string& request_id,
    const OHOS::NWeb::NWebDevicePermissionRequestBase& request_info,
    const std::vector<OHOS::NWeb::NWebDevicePermissionDeviceIdentifier>& devices) {
  if (device_permission_delegate_ == nullptr) {
    WVLOG_E("OnDevicePicker device_permission_delegate_ is null");
    return nullptr;
  }

  auto* wrapper = new ::NWebDevicePermissionRequestCallbackWrapper();
  wrapper->delegate = this;
  wrapper->request_id = request_id;

  auto result_callback = std::make_shared<DevicePermissionResultCallbackImpl>(
      this, wrapper);

  device_permission_delegate_->OnDevicePicker(
      nweb_id, request_id, request_info, devices, result_callback);
  return wrapper;
}

namespace {

// Marks |wrapper| answered; returns false (with a warning) if it was already
// answered by a previous Select/Cancel. Must run on the UI thread.
bool MarkWrapperAnswered(::NWebDevicePermissionRequestCallbackWrapper* wrapper,
                         const char* action) {
  if (wrapper->answered) {
    WVLOG_W("%{public}s wrapper already answered", action);
    return false;
  }
  wrapper->answered = true;
  return true;
}

// Resolves a picker Select on the UI thread (all wrapper fields and the Mojo
// callback are UI-thread-only).
void ResolveSelectOnUIThread(
    ::NWebDevicePermissionRequestCallbackWrapper* wrapper,
    OHOS::NWeb::NWebDevicePermissionDeviceIdentifier device) {
  if (wrapper == nullptr) {
    WVLOG_E("Select wrapper is null");
    return;
  }
  if (!MarkWrapperAnswered(wrapper, "Select")) {
    return;
  }

  if (wrapper->granted_callback) {
    wrapper->granted_callback(device.device_key.c_str(), wrapper->nweb_id,
                              wrapper->granted_callback_context);
  } else {
    WVLOG_W("Select granted_callback is NULL! device_key=%{public}s",
            device.device_key.c_str());
  }

  if (wrapper->mojo_callback && wrapper->mojo_callback_deleter) {
    using GetPermissionCallback =
        blink::mojom::WebUsbService::GetPermissionCallback;
    auto* cb = static_cast<GetPermissionCallback*>(wrapper->mojo_callback);
    std::move(*cb).Run(BuildUsbDeviceInfo(device));
    wrapper->mojo_callback_deleter(wrapper->mojo_callback);
    wrapper->mojo_callback = nullptr;
    wrapper->mojo_callback_deleter = nullptr;
  } else {
    // App answered synchronously before RunChooser stored the Mojo callback.
    // Stash the device so RunChooser can resolve it once the callback is set.
    wrapper->pending_answer = true;
    wrapper->pending_device = BuildUsbDeviceInfo(device);
  }
  // The wrapper is intentionally leaked: queued Select/Cancel tasks may still
  // reference it. Further calls are ignored via wrapper->answered.
}

// Resolves a picker Cancel on the UI thread.
void ResolveCancelOnUIThread(
    ::NWebDevicePermissionRequestCallbackWrapper* wrapper) {
  if (wrapper == nullptr) {
    WVLOG_E("Cancel wrapper is null");
    return;
  }
  if (!MarkWrapperAnswered(wrapper, "Cancel")) {
    return;
  }
  LOG(INFO) << "Cancel called nweb_id=" << wrapper->nweb_id;

  // The chooser may still be held by the Mojo pipe, so unregister explicitly.
  // Only unregister this request: a newer picker may already have replaced
  // it on the same page, and its bookkeeping must survive.
  if (auto* usb_delegate = arkweb::ArkWebUsbDelegate::GetInstance()) {
    usb_delegate->UnregisterActivePicker(wrapper->nweb_id, wrapper->request_id);
  }

  // Resolve the Mojo callback with nullptr (no device selected).
  if (wrapper->mojo_callback && wrapper->mojo_callback_deleter) {
    using GetPermissionCallback =
        blink::mojom::WebUsbService::GetPermissionCallback;
    auto* cb = static_cast<GetPermissionCallback*>(wrapper->mojo_callback);
    std::move(*cb).Run(nullptr);
    wrapper->mojo_callback_deleter(wrapper->mojo_callback);
    wrapper->mojo_callback = nullptr;
    wrapper->mojo_callback_deleter = nullptr;
  } else {
    // App answered synchronously before RunChooser stored the Mojo callback.
    // Stash a null device (cancel) so RunChooser can resolve it once the
    // callback is set.
    wrapper->pending_answer = true;
    wrapper->pending_device = nullptr;
  }
  // The wrapper is intentionally NOT deleted here; see the matching comment
  // in ResolveSelectOnUIThread.
}

}  // namespace

namespace {

// Builds the revoked-permission event forwarded to the application layer.
static NWebDevicePermissionRevokedEvent BuildPermissionRevokedEvent(
    const std::string& origin,
    const std::string& device_guid,
    bool is_incognito,
    int32_t vendor_id,
    int32_t product_id) {
  NWebDevicePermissionRevokedEvent event;
  event.hardware_type = NWebDevicePermissionHardwareType::USB;
  event.origin = origin;
  event.is_incognito = is_incognito;
  event.device.device_key = device_guid;
  event.device.vendor_id = vendor_id;
  event.device.product_id = product_id;
  return event;
}

}  // namespace

void NWebDevicePermissionHandlerDelegate::Select(
    ::NWebDevicePermissionRequestCallbackWrapper* wrapper,
    const OHOS::NWeb::NWebDevicePermissionDeviceIdentifier& device) {
  // Select may arrive on a non-UI thread; dedup happens on the UI thread.
  content::GetUIThreadTaskRunner({})->PostTask(
      FROM_HERE,
      base::BindOnce(&ResolveSelectOnUIThread, wrapper, device));
}

void NWebDevicePermissionHandlerDelegate::Cancel(
    ::NWebDevicePermissionRequestCallbackWrapper* wrapper) {
  content::GetUIThreadTaskRunner({})->PostTask(
      FROM_HERE, base::BindOnce(&ResolveCancelOnUIThread, wrapper));
}

void NWebDevicePermissionHandlerDelegate::NotifyPermissionRevoked(
    const PermissionRevokedParams& params) {
  if (device_permission_delegate_ == nullptr) {
    WVLOG_E("NotifyPermissionRevoked device_permission_delegate_ is null");
    return;
  }

  device_permission_delegate_->OnPermissionRevoked(
      params.nweb_id,
      BuildPermissionRevokedEvent(params.origin, params.device_guid,
                                  params.is_incognito, params.vendor_id,
                                  params.product_id));
}

void NWebDevicePermissionHandlerDelegate::NotifyDeviceListUpdated(
    int32_t nweb_id,
    const OHOS::NWeb::NWebDeviceListUpdateEvent& event) {
  if (device_permission_delegate_ == nullptr) {
    WVLOG_E("NotifyDeviceListUpdated device_permission_delegate_ is null");
    return;
  }
  device_permission_delegate_->OnDeviceListUpdated(nweb_id, event);
}

void NWebDevicePermissionHandlerDelegate::NotifyQueryDevicePermission(
    int32_t nweb_id,
    std::shared_ptr<NWebPermissionOriginsResultCallback> callback) {
  if (device_permission_delegate_ == nullptr) {
    WVLOG_E("NotifyQueryDevicePermission "
            "device_permission_delegate_ is null");
    if (callback) {
      callback->OnReply("");
    }
    return;
  }

  device_permission_delegate_->OnQueryDevicePermission(
      nweb_id, std::move(callback));
}

}  // namespace OHOS::NWeb

// Free function from the header. Implemented here to keep the nweb_impl.h
// dependency inside the cef_nweb target.
OHOS::NWeb::NWebDevicePermissionHandlerDelegate*
GetDevicePermissionHandlerDelegateForNWeb(int32_t nweb_id) {
  auto* nweb = OHOS::NWeb::NWebImpl::FromID(nweb_id);
  if (nweb == nullptr) {
    WVLOG_E("GetDevicePermissionHandlerDelegateForNWeb: no NWebImpl for "
            "nweb_id=%{public}d",
            nweb_id);
    return nullptr;
  }
  auto delegate_interface = nweb->GetNWebDelegateInterface();
  if (delegate_interface == nullptr) {
    WVLOG_E("GetDevicePermissionHandlerDelegateForNWeb: delegate interface is "
            "null for nweb_id=%{public}d",
            nweb_id);
    return nullptr;
  }
  auto handler = delegate_interface->GetDevicePermissionHandlerDelegate();
  if (handler == nullptr) {
    WVLOG_E("GetDevicePermissionHandlerDelegateForNWeb: handler is null for "
            "nweb_id=%{public}d",
            nweb_id);
    return nullptr;
  }
  return handler.get();
}

// Returns the IDs of all live NWeb instances.
std::vector<int32_t> GetAllNWebIds() {
  return OHOS::NWeb::NWebImpl::GetAllNWebIds();
}

