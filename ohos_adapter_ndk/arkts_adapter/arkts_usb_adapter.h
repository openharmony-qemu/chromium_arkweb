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

#ifndef ARKTS_USB_ADAPTER_H
#define ARKTS_USB_ADAPTER_H

#include "napi/native_api.h"
#include "js_native_api.h"
#include <functional>
#include <string>
#include <vector>

struct OhosUsbEndpoint {
    int address;
    int attributes;
    int maxPacketSize;
    int interval;
    int direction;   // 0: OUT, 1: IN (derived from address bit 7)
    int number;      // endpoint number (address & 0x0F)
    int type;        // transfer type (attributes & 0x03)
    int interfaceId; // owning interface id
};

struct OhosUsbInterface {
    int id;
    int alternateSetting;
    int interfaceClass;
    int interfaceSubClass;
    int interfaceProtocol;
    std::string interfaceName;
    std::vector<OhosUsbEndpoint> endpoints;
};

struct OhosUsbConfiguration {
    int configurationValue;
    int maxPower;
    std::vector<OhosUsbInterface> interfaces;
};

struct OhosUsbDevice {
    int busNum;
    int devAddr;
    int vendorId;
    int productId;
    int batchId;
    std::string name;
    std::string manufacturerName;
    std::string productName;
    std::string version;
    std::string serialNumber;
    int protocol;
    int deviceClass;
    int deviceSubClass;
    int deviceProtocol;
    int pid;
    int vid;
    std::vector<OhosUsbConfiguration> configs;
};

struct OhosUsbPipe {
    int busNum;
    int devAddr;
    int interfaceId;
};

// Callback invoked when a USB device is attached or detached.
// The OhosUsbDevice is passed by const reference.
using UsbDeviceEventCallback = std::function<void(const OhosUsbDevice&)>;

class ArktsUsbAdapter {
public:
    static std::vector<OhosUsbDevice> RequestDevices(napi_env env);
    static OhosUsbPipe ConnectDevice(napi_env env, int busNum, int devAddr);
    static int ClosePipe(napi_env env, const OhosUsbPipe& pipe);

    // Registers callbacks for USB device attach/detach events via the OHOS
    // Common Event API (COMMON_EVENT_USB_DEVICE_ATTACHED /
    // COMMON_EVENT_USB_DEVICE_DETACHED). The system publishes the full device
    // JSON (UsbDevice::getJsonString) in the event data; the adapter parses it
    // into OhosUsbDevice before invoking the callback. The callbacks may be
    // invoked on a common event worker thread; the caller is responsible for
    // thread safety (e.g. post task to UI thread).
    static void RegisterDeviceEventCallbacks(
        UsbDeviceEventCallback on_attached,
        UsbDeviceEventCallback on_detached);

    // Unregisters the device event callbacks and cleans up OHOS common event
    // subscription resources.
    static void UnregisterDeviceEventCallbacks();

    // ---- Async helpers (run on a worker ark-runtime thread) ----

    // Queries @ohos.usbManager.hasRight(deviceName) asynchronously. The callback
    // is invoked on a worker thread; the caller must PostTask to the UI thread
    // if needed.
    static void HasRightAsync(napi_env env, const std::string& deviceName,
                              std::function<void(bool)> callback);

    // Calls @ohos.usbManager.requestRight(deviceName) asynchronously. The
    // callback is invoked on a worker thread after the system dialog is
    // answered (or timeout).
    static void RequestRightAsync(napi_env env, const std::string& deviceName,
                                  std::function<void(bool)> callback);

    // Parameters for BulkTransferAsync.
    struct Bulk {
        OhosUsbPipe pipe;
        int endpointAddr = 0;
        int direction = 0;  // 0: OUT, 1: IN
        std::vector<uint8_t> data;
        int timeout = 0;
    };

    // Calls @ohos.usbManager.bulkTransfer(pipe, endpoint, buffer, timeout)
    // asynchronously. The callback receives (bytes_transferred, received_data).
    // For INBOUND transfers, received_data contains the bytes read.
    static void BulkTransferAsync(
        napi_env env, const Bulk& transfer,
        std::function<void(int, std::vector<uint8_t>)> callback);

    // Parameters for ControlTransferAsync.
    struct Control {
        OhosUsbPipe pipe;
        int bmRequestType = 0;
        int bRequest = 0;
        int wValue = 0;
        int wIndex = 0;
        std::vector<uint8_t> data;
        int timeout = 0;
    };

    // Calls @ohos.usbManager.usbControlTransfer(pipe, requestParams, timeout)
    // asynchronously. The callback receives (bytes_transferred, received_data).
    static void ControlTransferAsync(
        napi_env env, const Control& transfer,
        std::function<void(int, std::vector<uint8_t>)> callback);

    // Claims a USB interface synchronously. Returns 0 on success, -1 on error.
    static int ClaimInterface(napi_env env, const OhosUsbPipe& pipe,
                              const OhosUsbInterface& iface);

    // Releases a USB interface synchronously. Returns 0 on success, -1 on error.
    static int ReleaseInterface(napi_env env, const OhosUsbPipe& pipe,
                                const OhosUsbInterface& iface);
};

#endif // ARKTS_USB_ADAPTER_H
