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

#ifndef ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_USB_ARKWEB_USB_DEVICE_IMPL_H_
#define ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_USB_ARKWEB_USB_DEVICE_IMPL_H_

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "base/memory/weak_ptr.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "services/device/public/mojom/usb_device.mojom.h"
#include "arkweb/ohos_adapter_ndk/arkts_adapter/arkts_usb_adapter.h"

namespace arkweb {

class ArkWebUsbDelegate;

// ArkWebUsbDeviceImpl implements device::mojom::UsbDevice for ArkWeb.
//
// Lifecycle: an instance is created by ArkWebUsbDelegate::GetDevice() when
// the renderer requests a device connection (after the user has selected the
// device via the picker). The instance is bound to a Mojo pipe via
// mojo::MakeSelfOwnedReceiver, so it self-deletes when the pipe is closed
// (e.g. the page calls USBDevice.close() or navigates away).
//
// Permission model:
//  - Open() checks granted_set_ via the delegate to determine whether the
//    device has been granted permission. If not granted, Open resolves with
//    ACCESS_DENIED.
//  - If granted, Open calls ArktsUsbAdapter::ConnectDevice to establish the
//    OHOS USB pipe.
//  - All transfer/interface methods route through ArktsUsbAdapter to the
//    @ohos.usbManager NAPI.
class ArkWebUsbDeviceImpl : public device::mojom::UsbDevice {
 public:
  // Creates an ArkWebUsbDeviceImpl bound to |device_receiver| and connects
  // |device_client|. The |ohos_device| carries the raw OHOS device descriptor
  // (busNum, devAddr, configs, etc.) needed for ArktsUsbAdapter calls.
  // |nweb_id| identifies the NWeb instance for permission checks.
  // |delegate| is the owning ArkWebUsbDelegate (unowned, must outlive this
  // instance, which is guaranteed because the delegate is a process-wide
  // singleton).
  static void Create(
      const OhosUsbDevice& ohos_device,
      int32_t nweb_id,
      ArkWebUsbDelegate* delegate,
      mojo::PendingReceiver<device::mojom::UsbDevice> device_receiver,
      mojo::PendingRemote<device::mojom::UsbDeviceClient> device_client);

  ArkWebUsbDeviceImpl(const OhosUsbDevice& ohos_device,
                      int32_t nweb_id,
                      ArkWebUsbDelegate* delegate);
  ~ArkWebUsbDeviceImpl() override;

  ArkWebUsbDeviceImpl(const ArkWebUsbDeviceImpl&) = delete;
  ArkWebUsbDeviceImpl& operator=(const ArkWebUsbDeviceImpl&) = delete;

  // device::mojom::UsbDevice
  void Open(OpenCallback callback) override;
  void Close(CloseCallback callback) override;
  void SetConfiguration(uint8_t value, SetConfigurationCallback callback) override;
  void ClaimInterface(uint8_t interface_number,
                      ClaimInterfaceCallback callback) override;
  void ReleaseInterface(uint8_t interface_number,
                        ReleaseInterfaceCallback callback) override;
  void SetInterfaceAlternateSetting(uint8_t interface_number,
                                    uint8_t alternate_setting,
                                    SetInterfaceAlternateSettingCallback callback) override;
  void Reset(ResetCallback callback) override;
  void ClearHalt(device::mojom::UsbTransferDirection direction,
                 uint8_t endpoint_number,
                 ClearHaltCallback callback) override;
  void ControlTransferIn(device::mojom::UsbControlTransferParamsPtr params,
                         uint32_t length,
                         uint32_t timeout,
                         ControlTransferInCallback callback) override;
  void ControlTransferOut(device::mojom::UsbControlTransferParamsPtr params,
                          base::span<const uint8_t> data,
                          uint32_t timeout,
                          ControlTransferOutCallback callback) override;
  void GenericTransferIn(uint8_t endpoint_number,
                         uint32_t length,
                         uint32_t timeout,
                         GenericTransferInCallback callback) override;
  void GenericTransferOut(uint8_t endpoint_number,
                          base::span<const uint8_t> data,
                          uint32_t timeout,
                          GenericTransferOutCallback callback) override;
  void IsochronousTransferIn(uint8_t endpoint_number,
                             const std::vector<uint32_t>& packet_lengths,
                             uint32_t timeout,
                             IsochronousTransferInCallback callback) override;
  void IsochronousTransferOut(uint8_t endpoint_number,
                              base::span<const uint8_t> data,
                              const std::vector<uint32_t>& packet_lengths,
                              uint32_t timeout,
                              IsochronousTransferOutCallback callback) override;

 private:
  // Finds the OhosUsbInterface with the given interface_number in the device's
  // active configuration. Returns nullptr if not found.
  const OhosUsbInterface* FindInterface(uint8_t interface_number) const;

  // Finds an endpoint by number and direction in the given interface.
  const OhosUsbEndpoint* FindEndpoint(uint8_t interface_number,
                                       int direction) const;

  // Converts a Mojo UsbControlTransferParams to OHOS bmRequestType.
  // Returns the 8-bit bmRequestType byte.
  uint8_t BuildBmRequestType(
      const device::mojom::UsbControlTransferParams& params) const;

  // Asynchronously requests system USB permission (hasRight then requestRight)
  // before connecting the device. Called by Open() after the application-layer
  // permission check (granted_set_) passes.
  void RequestRightAndOpen(OpenCallback callback);

  // Called when the system requestRight dialog is answered. If granted,
  // proceeds to connect the device; otherwise resolves with ACCESS_DENIED.
  void OnRequestRightComplete(OpenCallback callback, bool granted);

  // Connects the OHOS USB pipe and resolves the Open callback with success.
  void ConnectAndResolve(OpenCallback callback);

  // The raw OHOS device descriptor (busNum, devAddr, configs, interfaces,
  // endpoints). Used for ArktsUsbAdapter calls.
  OhosUsbDevice ohos_device_;

  // The device name used for hasRight/requestRight calls (guid format:
  // "name:busNum:devAddr").
  std::string device_name_;

  // The NWeb instance ID for permission checks.
  int32_t nweb_id_;

  // The owning delegate (unowned, process-wide singleton).
  ArkWebUsbDelegate* delegate_;

  // The OHOS USB pipe (established in Open, closed in Close/destructor).
  OhosUsbPipe pipe_;
  bool pipe_open_ = false;

  // Client remote for notifying OnDeviceOpened/OnDeviceClosed.
  mojo::Remote<device::mojom::UsbDeviceClient> client_;

  // Set of claimed interface numbers.
  std::set<uint8_t> claimed_interfaces_;

  // WeakPtrFactory for posting async callbacks back to this instance.
  base::WeakPtrFactory<ArkWebUsbDeviceImpl> weak_factory_{this};
};

}  // namespace arkweb

#endif  // ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_USB_ARKWEB_USB_DEVICE_IMPL_H_
