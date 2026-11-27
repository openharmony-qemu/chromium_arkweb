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

#include "arkweb/chromium_ext/chrome/browser/usb/arkweb_usb_device_impl.h"

#include <algorithm>
#include <utility>

#include "arkweb/chromium_ext/chrome/browser/usb/arkweb_usb_delegate.h"
#include "base/logging.h"
#include "base/task/single_thread_task_runner.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/browser_task_traits.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"

namespace arkweb {

namespace {

// USB transfer results arrive on an Arkts adapter worker thread, but the
// response callbacks are bound to the UI-thread Mojo receiver sequence.
// Running a Mojo callback off its sequence races the receiver's internal
// state. These helpers post the result to the UI thread first. |cb| is
// shared_ptr-held and moved into the posted task, so it stays valid even if
// the device impl is destroyed while the transfer is in flight.
// Note: base::BindOnce rejects capturing lambdas, so the posted task uses a
// stateless lambda with the result state passed as bound arguments.

// Variant for IN transfers: the callback receives (status, data).
template <typename CallbackType>
void PostTransferInResultToUIThread(std::shared_ptr<CallbackType> cb,
                                    int result,
                                    std::vector<uint8_t> received) {
  content::GetUIThreadTaskRunner({})->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](std::shared_ptr<CallbackType> cb, int result,
             std::vector<uint8_t> received) {
            if (result >= 0) {
              std::move(*cb).Run(device::mojom::UsbTransferStatus::COMPLETED,
                                 base::span<const uint8_t>(received));
            } else {
              std::move(*cb).Run(
                  device::mojom::UsbTransferStatus::TRANSFER_ERROR, {});
            }
          },
          std::move(cb), result, std::move(received)));
}

// Variant for OUT transfers: the callback receives only (status).
template <typename CallbackType>
void PostTransferOutResultToUIThread(std::shared_ptr<CallbackType> cb,
                                     int result) {
  content::GetUIThreadTaskRunner({})->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](std::shared_ptr<CallbackType> cb, int result) {
            if (result >= 0) {
              std::move(*cb).Run(device::mojom::UsbTransferStatus::COMPLETED);
            } else {
              std::move(*cb).Run(
                  device::mojom::UsbTransferStatus::TRANSFER_ERROR);
            }
          },
          std::move(cb), result));
}

}  // namespace

// static
void ArkWebUsbDeviceImpl::Create(
    const OhosUsbDevice& ohos_device,
    int32_t nweb_id,
    ArkWebUsbDelegate* delegate,
    mojo::PendingReceiver<device::mojom::UsbDevice> device_receiver,
    mojo::PendingRemote<device::mojom::UsbDeviceClient> device_client) {

  auto impl = std::make_unique<ArkWebUsbDeviceImpl>(ohos_device, nweb_id, delegate);

  // Bind the client remote BEFORE transferring ownership to SelfOwnedReceiver,
  // since MakeSelfOwnedReceiver may delete the impl when the pipe is closed.
  impl->client_.Bind(std::move(device_client));
  if (impl->client_.is_connected()) {
    impl->client_.set_disconnect_handler(base::BindOnce(
        []() { LOG(INFO) << "ArkWebUsbDeviceImpl client disconnected"; }));
  }

  mojo::MakeSelfOwnedReceiver(std::move(impl), std::move(device_receiver));
}

ArkWebUsbDeviceImpl::ArkWebUsbDeviceImpl(const OhosUsbDevice& ohos_device,
                                         int32_t nweb_id,
                                         ArkWebUsbDelegate* delegate)
    : ohos_device_(ohos_device),
      nweb_id_(nweb_id),
      delegate_(delegate) {
  device_name_ = ohos_device_.name;
  pipe_.busNum = ohos_device_.busNum;
  pipe_.devAddr = ohos_device_.devAddr;
  pipe_.interfaceId = 0;  // Set per-interface in ClaimInterface
}

ArkWebUsbDeviceImpl::~ArkWebUsbDeviceImpl() {
  if (pipe_open_) {
    ArktsUsbAdapter::ClosePipe(nullptr, pipe_);
    pipe_open_ = false;
  }
}

const OhosUsbInterface* ArkWebUsbDeviceImpl::FindInterface(
    uint8_t interface_number) const {
  for (const auto& cfg : ohos_device_.configs) {
    for (const auto& iface : cfg.interfaces) {
      if (iface.id == interface_number) {
        return &iface;
      }
    }
  }
  return nullptr;
}

const OhosUsbEndpoint* ArkWebUsbDeviceImpl::FindEndpoint(
    uint8_t interface_number, int direction) const {
  const OhosUsbInterface* iface = FindInterface(interface_number);
  if (!iface) {
    return nullptr;
  }
  for (const auto& ep : iface->endpoints) {
    if (ep.direction == direction) {
      return &ep;
    }
  }
  return nullptr;
}

uint8_t ArkWebUsbDeviceImpl::BuildBmRequestType(
    const device::mojom::UsbControlTransferParams& params) const {
  // bmRequestType: bit 7 = direction (0=OUT, 1=IN),
  // bits 5-6 = type, bits 0-4 = recipient
  uint8_t bmRequestType = 0;
  // Direction is determined by whether this is TransferIn or TransferOut;
  // the caller sets it. Here we encode type and recipient.
  switch (params.type) {
    case device::mojom::UsbControlTransferType::STANDARD:
      bmRequestType |= 0x00;
      break;
    case device::mojom::UsbControlTransferType::CLASS:
      bmRequestType |= 0x20;
      break;
    case device::mojom::UsbControlTransferType::VENDOR:
      bmRequestType |= 0x40;
      break;
    case device::mojom::UsbControlTransferType::RESERVED:
      bmRequestType |= 0x60;
      break;
  }
  switch (params.recipient) {
    case device::mojom::UsbControlTransferRecipient::DEVICE:
      bmRequestType |= 0x00;
      break;
    case device::mojom::UsbControlTransferRecipient::INTERFACE:
      bmRequestType |= 0x01;
      break;
    case device::mojom::UsbControlTransferRecipient::ENDPOINT:
      bmRequestType |= 0x02;
      break;
    case device::mojom::UsbControlTransferRecipient::OTHER:
      bmRequestType |= 0x03;
      break;
  }
  return bmRequestType;
}

void ArkWebUsbDeviceImpl::Open(OpenCallback callback) {
  LOG(INFO) << "ArkWebUsbDeviceImpl::Open name=" << device_name_
            << " nweb_id=" << nweb_id_;

  // Check if the device has been granted permission via the picker.
  // The device guid (ohos_device_.name) must be in the delegate's granted_set_.
  if (!delegate_ || !delegate_->IsDeviceGranted(device_name_)) {
    LOG(WARNING) << "ArkWebUsbDeviceImpl::Open permission denied for guid="
                 << device_name_;
    std::move(callback).Run(
        device::mojom::UsbOpenDeviceResult::NewError(
            device::mojom::UsbOpenDeviceError::ACCESS_DENIED));
    return;
  }

  // Asynchronously request system USB permission (hasRight then requestRight)
  // before connecting the device.
  RequestRightAndOpen(std::move(callback));
}

void ArkWebUsbDeviceImpl::RequestRightAndOpen(OpenCallback callback) {
  auto shared_cb = std::make_shared<OpenCallback>(std::move(callback));
  // Pre-fetch WeakPtr on the UI thread; GetWeakPtr() is not thread-safe and
  // must be called on the sequence the factory is bound to (UI thread).
  auto weak_this = weak_factory_.GetWeakPtr();
  std::string device_name = device_name_;

  ArktsUsbAdapter::HasRightAsync(nullptr, device_name,
      [weak_this, shared_cb, device_name](bool hasRight) {
        if (hasRight) {
          content::GetUIThreadTaskRunner({})->PostTask(
              FROM_HERE,
              base::BindOnce(&ArkWebUsbDeviceImpl::ConnectAndResolve,
                             weak_this, std::move(*shared_cb)));
          return;
        }
        ArktsUsbAdapter::RequestRightAsync(nullptr, device_name,
            [weak_this, shared_cb](bool granted) {
              content::GetUIThreadTaskRunner({})->PostTask(
                  FROM_HERE,
                  base::BindOnce(&ArkWebUsbDeviceImpl::OnRequestRightComplete,
                                 weak_this, std::move(*shared_cb), granted));
            });
      });
}

void ArkWebUsbDeviceImpl::OnRequestRightComplete(OpenCallback callback,
                                                  bool granted) {
  if (!granted) {
    LOG(WARNING) << "ArkWebUsbDeviceImpl::Open requestRight denied for name="
                 << device_name_;
    std::move(callback).Run(
        device::mojom::UsbOpenDeviceResult::NewError(
            device::mojom::UsbOpenDeviceError::ACCESS_DENIED));
    return;
  }
  ConnectAndResolve(std::move(callback));
}

void ArkWebUsbDeviceImpl::ConnectAndResolve(OpenCallback callback) {
  pipe_ = ArktsUsbAdapter::ConnectDevice(
      nullptr, ohos_device_.busNum, ohos_device_.devAddr);
  if (pipe_.busNum == 0 && pipe_.devAddr == 0) {
    LOG(ERROR) << "ArkWebUsbDeviceImpl::ConnectAndResolve ConnectDevice failed";
    std::move(callback).Run(
        device::mojom::UsbOpenDeviceResult::NewError(
            device::mojom::UsbOpenDeviceError::ACCESS_DENIED));
    return;
  }
  pipe_open_ = true;
  if (client_.is_connected()) {
    client_->OnDeviceOpened();
  }
  std::move(callback).Run(
      device::mojom::UsbOpenDeviceResult::NewSuccess(
          device::mojom::UsbOpenDeviceSuccess::OK));
}

void ArkWebUsbDeviceImpl::Close(CloseCallback callback) {
  if (pipe_open_) {
    ArktsUsbAdapter::ClosePipe(nullptr, pipe_);
    pipe_open_ = false;
    claimed_interfaces_.clear();
    if (client_.is_connected()) {
      client_->OnDeviceClosed();
    }
  }
  std::move(callback).Run();
}

void ArkWebUsbDeviceImpl::SetConfiguration(uint8_t value,
                                            SetConfigurationCallback callback) {
  // OHOS usbManager does not have a direct setConfiguration API.
  // The configuration is typically set by the system when the device is
  // connected. We report success.
  std::move(callback).Run(true);
}

void ArkWebUsbDeviceImpl::ClaimInterface(uint8_t interface_number,
                                          ClaimInterfaceCallback callback) {

  const OhosUsbInterface* iface = FindInterface(interface_number);
  if (!iface) {
    LOG(ERROR) << "ArkWebUsbDeviceImpl::ClaimInterface interface not found";
    std::move(callback).Run(
        device::mojom::UsbClaimInterfaceResult::kFailure);
    return;
  }

  if (!pipe_open_) {
    LOG(ERROR) << "ArkWebUsbDeviceImpl::ClaimInterface device not open";
    std::move(callback).Run(
        device::mojom::UsbClaimInterfaceResult::kFailure);
    return;
  }

  // Set the pipe's interfaceId for this claim.
  OhosUsbPipe iface_pipe = pipe_;
  iface_pipe.interfaceId = interface_number;

  int ret = ArktsUsbAdapter::ClaimInterface(nullptr, iface_pipe, *iface);
  if (ret == 0) {
    claimed_interfaces_.insert(interface_number);
    std::move(callback).Run(
        device::mojom::UsbClaimInterfaceResult::kSuccess);
  } else {
    LOG(ERROR) << "ArkWebUsbDeviceImpl::ClaimInterface failed ret=" << ret;
    std::move(callback).Run(
        device::mojom::UsbClaimInterfaceResult::kFailure);
  }
}

void ArkWebUsbDeviceImpl::ReleaseInterface(
    uint8_t interface_number,
    ReleaseInterfaceCallback callback) {

  const OhosUsbInterface* iface = FindInterface(interface_number);
  if (!iface) {
    std::move(callback).Run(false);
    return;
  }

  if (!pipe_open_) {
    std::move(callback).Run(false);
    return;
  }

  OhosUsbPipe iface_pipe = pipe_;
  iface_pipe.interfaceId = interface_number;

  int ret = ArktsUsbAdapter::ReleaseInterface(nullptr, iface_pipe, *iface);
  if (ret == 0) {
    claimed_interfaces_.erase(interface_number);
    std::move(callback).Run(true);
  } else {
    std::move(callback).Run(false);
  }
}

void ArkWebUsbDeviceImpl::SetInterfaceAlternateSetting(
    uint8_t interface_number,
    uint8_t alternate_setting,
    SetInterfaceAlternateSettingCallback callback) {
  // OHOS usbManager does not expose a direct setInterfaceAlternateSetting.
  // Report success as the alternate setting is typically managed by the
  // system.
  std::move(callback).Run(true);
}

void ArkWebUsbDeviceImpl::Reset(ResetCallback callback) {
  // OHOS usbManager does not expose a direct reset API.
  // Close and reopen the pipe as a best-effort reset.
  if (pipe_open_) {
    ArktsUsbAdapter::ClosePipe(nullptr, pipe_);
    pipe_open_ = false;
    claimed_interfaces_.clear();
  }
  pipe_ = ArktsUsbAdapter::ConnectDevice(
      nullptr, ohos_device_.busNum, ohos_device_.devAddr);
  if (pipe_.busNum == 0 && pipe_.devAddr == 0) {
    LOG(ERROR) << "ArkWebUsbDeviceImpl::Reset ConnectDevice failed";
    std::move(callback).Run(false);
    return;
  }
  pipe_open_ = true;
  std::move(callback).Run(true);
}

void ArkWebUsbDeviceImpl::ClearHalt(
    device::mojom::UsbTransferDirection direction,
    uint8_t endpoint_number,
    ClearHaltCallback callback) {
  // OHOS usbManager does not expose clearHalt directly.
  // Report success as a no-op.
  std::move(callback).Run(true);
}

void ArkWebUsbDeviceImpl::ControlTransferIn(
    device::mojom::UsbControlTransferParamsPtr params,
    uint32_t length,
    uint32_t timeout,
    ControlTransferInCallback callback) {
  if (!pipe_open_) {
    std::move(callback).Run(
        device::mojom::UsbTransferStatus::TRANSFER_ERROR, {});
    return;
  }

  // bmRequestType: IN direction (bit 7 = 1)
  uint8_t bmRequestType = BuildBmRequestType(*params) | 0x80;
  int bRequest = params->request;
  int wValue = params->value;
  int wIndex = params->index;

  // Cap length to prevent OOM from untrusted renderer. USB control transfers
  // are limited to 65535 bytes per the USB specification.
  if (length > 65535) {
    std::move(callback).Run(
        device::mojom::UsbTransferStatus::TRANSFER_ERROR, {});
    return;
  }

  std::vector<uint8_t> buffer(length, 0);
  auto cb = std::make_shared<ControlTransferInCallback>(std::move(callback));
  ArktsUsbAdapter::Control transfer;
  transfer.pipe = pipe_;
  transfer.bmRequestType = bmRequestType;
  transfer.bRequest = bRequest;
  transfer.wValue = wValue;
  transfer.wIndex = wIndex;
  transfer.data = std::move(buffer);
  transfer.timeout = static_cast<int>(timeout);
  ArktsUsbAdapter::ControlTransferAsync(
      nullptr, transfer,
      [cb](int result, std::vector<uint8_t> received) {
        PostTransferInResultToUIThread(cb, result, std::move(received));
      });
}

void ArkWebUsbDeviceImpl::ControlTransferOut(
    device::mojom::UsbControlTransferParamsPtr params,
    base::span<const uint8_t> data,
    uint32_t timeout,
    ControlTransferOutCallback callback) {
  if (!pipe_open_) {
    std::move(callback).Run(
        device::mojom::UsbTransferStatus::TRANSFER_ERROR);
    return;
  }

  // bmRequestType: OUT direction (bit 7 = 0)
  uint8_t bmRequestType = BuildBmRequestType(*params);
  int bRequest = params->request;
  int wValue = params->value;
  int wIndex = params->index;

  std::vector<uint8_t> buffer(data.begin(), data.end());

  auto cb = std::make_shared<ControlTransferOutCallback>(std::move(callback));
  ArktsUsbAdapter::Control transfer;
  transfer.pipe = pipe_;
  transfer.bmRequestType = bmRequestType;
  transfer.bRequest = bRequest;
  transfer.wValue = wValue;
  transfer.wIndex = wIndex;
  transfer.data = std::move(buffer);
  transfer.timeout = static_cast<int>(timeout);
  ArktsUsbAdapter::ControlTransferAsync(
      nullptr, transfer,
      [cb](int result, std::vector<uint8_t> /*received*/) {
        PostTransferOutResultToUIThread(cb, result);
      });
}

void ArkWebUsbDeviceImpl::GenericTransferIn(
    uint8_t endpoint_number,
    uint32_t length,
    uint32_t timeout,
    GenericTransferInCallback callback) {
  if (!pipe_open_) {
    std::move(callback).Run(
        device::mojom::UsbTransferStatus::TRANSFER_ERROR, {});
    return;
  }

  // Find the IN endpoint address for this endpoint number.
  // The endpoint address has direction bit (0x80) set for IN.
  int endpoint_addr = 0x80 | (endpoint_number & 0x0F);

  // Cap length to prevent OOM from untrusted renderer.
  if (length > 1048576) {
    std::move(callback).Run(
        device::mojom::UsbTransferStatus::TRANSFER_ERROR, {});
    return;
  }

  std::vector<uint8_t> buffer(length, 0);
  auto cb = std::make_shared<GenericTransferInCallback>(std::move(callback));
  ArktsUsbAdapter::Bulk transfer;
  transfer.pipe = pipe_;
  transfer.endpointAddr = endpoint_addr;
  transfer.direction = 1;  // IN
  transfer.data = std::move(buffer);
  transfer.timeout = static_cast<int>(timeout);
  ArktsUsbAdapter::BulkTransferAsync(
      nullptr, transfer,
      [cb](int result, std::vector<uint8_t> received) {
        PostTransferInResultToUIThread(cb, result, std::move(received));
      });
}

void ArkWebUsbDeviceImpl::GenericTransferOut(
    uint8_t endpoint_number,
    base::span<const uint8_t> data,
    uint32_t timeout,
    GenericTransferOutCallback callback) {
  if (!pipe_open_) {
    std::move(callback).Run(
        device::mojom::UsbTransferStatus::TRANSFER_ERROR);
    return;
  }

  int endpoint_addr = endpoint_number & 0x0F;
  std::vector<uint8_t> buffer(data.begin(), data.end());

  auto cb = std::make_shared<GenericTransferOutCallback>(std::move(callback));
  ArktsUsbAdapter::Bulk transfer;
  transfer.pipe = pipe_;
  transfer.endpointAddr = endpoint_addr;
  transfer.direction = 0;  // OUT
  transfer.data = std::move(buffer);
  transfer.timeout = static_cast<int>(timeout);
  ArktsUsbAdapter::BulkTransferAsync(
      nullptr, transfer,
      [cb](int result, std::vector<uint8_t> /*received*/) {
        PostTransferOutResultToUIThread(cb, result);
      });
}

void ArkWebUsbDeviceImpl::IsochronousTransferIn(
    uint8_t endpoint_number,
    const std::vector<uint32_t>& packet_lengths,
    uint32_t timeout,
    IsochronousTransferInCallback callback) {
  // OHOS usbManager does not expose isochronous transfer via NAPI.
  // Report transfer error.
  std::move(callback).Run({}, {});
}

void ArkWebUsbDeviceImpl::IsochronousTransferOut(
    uint8_t endpoint_number,
    base::span<const uint8_t> data,
    const std::vector<uint32_t>& packet_lengths,
    uint32_t timeout,
    IsochronousTransferOutCallback callback) {
  // OHOS usbManager does not expose isochronous transfer via NAPI.
  // Report transfer error.
  std::vector<device::mojom::UsbIsochronousPacketPtr> packets;
  for (uint32_t len : packet_lengths) {
    auto pkt = device::mojom::UsbIsochronousPacket::New();
    pkt->length = len;
    pkt->transferred_length = 0;
    pkt->status = device::mojom::UsbTransferStatus::TRANSFER_ERROR;
    packets.push_back(std::move(pkt));
  }
  std::move(callback).Run(std::move(packets));
}

}  // namespace arkweb
