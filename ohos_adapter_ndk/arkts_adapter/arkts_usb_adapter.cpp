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

#include "arkts_usb_adapter.h"

#include "base/logging.h"
#include <BasicServicesKit/oh_commonevent.h>
#include <BasicServicesKit/oh_commonevent_support.h>
#include <securec.h>
#include <cstring>
#include <functional>
#include <json/json.h>
#include <memory>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <algorithm>
#include <chrono>
#include <vector>

static napi_env GetEnv()
{
    static napi_env env = nullptr;
    if (!env) {
        napi_create_ark_runtime(&env);
    }
    return env;
}

static napi_value LoadUsbModule(napi_env env) {
    napi_value usbModule = nullptr;
    if (napi_load_module_with_info(env, "@ohos.usbManager", nullptr, &usbModule) != napi_ok) {
        return nullptr;
    }
    return usbModule;
}

static napi_value GetFn(napi_env env, napi_value obj, const char* name) {
    napi_value fn = nullptr;
    if (!obj || napi_get_named_property(env, obj, name, &fn) != napi_ok || !fn) {
        return nullptr;
    }
    return fn;
}

static int GetIntProp(napi_env env, napi_value obj, const char* name) {
    napi_value val = nullptr;
    int out = 0;
    if (napi_get_named_property(env, obj, name, &val) == napi_ok) {
        napi_get_value_int32(env, val, &out);
    }
    return out;
}

static std::string GetStrProp(napi_env env, napi_value obj, const char* name) {
    napi_value val = nullptr;
    char buf[256] = {0};
    size_t len = 0;
    if (napi_get_named_property(env, obj, name, &val) == napi_ok &&
        napi_get_value_string_utf8(env, val, buf, sizeof(buf), &len) == napi_ok) {
        return std::string(buf);
    }
    return std::string();
}

static void SetIntProp(napi_env env, napi_value obj, const char* name, int value) {
    napi_value val = nullptr;
    napi_create_int32(env, value, &val);
    napi_set_named_property(env, obj, name, val);
}

static napi_value BuildPipeObj(napi_env env, const OhosUsbPipe& pipe, int interfaceId) {
    napi_value pipeObj = nullptr;
    napi_create_object(env, &pipeObj);
    SetIntProp(env, pipeObj, "busNum", pipe.busNum);
    SetIntProp(env, pipeObj, "devAddress", pipe.devAddr);
    SetIntProp(env, pipeObj, "interfaceId", interfaceId);
    return pipeObj;
}

static napi_value BuildIfaceObj(napi_env env, const OhosUsbPipe& pipe,
                                const OhosUsbInterface& iface) {
    napi_value ifaceObj = nullptr;
    napi_create_object(env, &ifaceObj);
    SetIntProp(env, ifaceObj, "id", iface.id);
    SetIntProp(env, ifaceObj, "protocol", iface.interfaceProtocol);
    SetIntProp(env, ifaceObj, "clazz", iface.interfaceClass);
    SetIntProp(env, ifaceObj, "subClass", iface.interfaceSubClass);
    SetIntProp(env, ifaceObj, "alternateSetting", iface.alternateSetting);
    if (!iface.interfaceName.empty()) {
        napi_value nameVal = nullptr;
        napi_create_string_utf8(env, iface.interfaceName.c_str(),
                                iface.interfaceName.size(), &nameVal);
        napi_set_named_property(env, ifaceObj, "name", nameVal);
    }
    napi_value endpointsArr = nullptr;
    napi_create_array(env, &endpointsArr);
    for (size_t i = 0; i < iface.endpoints.size(); ++i) {
        const auto& ep = iface.endpoints[i];
        napi_value epObj = nullptr;
        napi_create_object(env, &epObj);
        SetIntProp(env, epObj, "address", ep.address);
        SetIntProp(env, epObj, "attributes", ep.attributes);
        SetIntProp(env, epObj, "interval", ep.interval);
        SetIntProp(env, epObj, "maxPacketSize", ep.maxPacketSize);
        SetIntProp(env, epObj, "direction", ep.direction);
        SetIntProp(env, epObj, "number", ep.number);
        SetIntProp(env, epObj, "type", ep.type);
        SetIntProp(env, epObj, "interfaceId", ep.interfaceId);
        napi_set_element(env, endpointsArr, i, epObj);
    }
    napi_set_named_property(env, ifaceObj, "endpoints", endpointsArr);
    return ifaceObj;
}

static std::mutex g_usb_event_mutex;
static UsbDeviceEventCallback g_on_attached = nullptr;
static UsbDeviceEventCallback g_on_detached = nullptr;
static CommonEvent_SubscribeInfo* g_usb_sub_info = nullptr;
static CommonEvent_Subscriber* g_usb_subscriber = nullptr;

static bool IsHostController(const std::string& name, const std::string& productName) {
    return name.find("Host Controller") != std::string::npos ||
           productName.find("Host Controller") != std::string::npos;
}

static void ForEachArrayElem(napi_env env, napi_value arr,
                             const std::function<void(napi_value)>& fn) {
    uint32_t count = 0;
    if (!arr || napi_get_array_length(env, arr, &count) != napi_ok) {
        return;
    }
    for (uint32_t i = 0; i < count; ++i) {
        napi_value elem = nullptr;
        if (napi_get_element(env, arr, i, &elem) == napi_ok && elem) {
            fn(elem);
        }
    }
}

static void ForEachPropElem(napi_env env, napi_value obj, const char* name,
                            const std::function<void(napi_value)>& fn) {
    napi_value arr = nullptr;
    if (napi_get_named_property(env, obj, name, &arr) != napi_ok) {
        return;
    }
    ForEachArrayElem(env, arr, fn);
}

static OhosUsbDevice ParseDeviceFromNapi(napi_env env, napi_value deviceObj) {
    OhosUsbDevice device;
    device.vendorId = GetIntProp(env, deviceObj, "vendorId");
    device.productId = GetIntProp(env, deviceObj, "productId");
    device.deviceClass = GetIntProp(env, deviceObj, "deviceClass");
    device.deviceSubClass = GetIntProp(env, deviceObj, "deviceSubClass");
    device.deviceProtocol = GetIntProp(env, deviceObj, "deviceProtocol");
    device.busNum = GetIntProp(env, deviceObj, "busNum");
    device.devAddr = GetIntProp(env, deviceObj, "devAddr");
    device.name = GetStrProp(env, deviceObj, "name");
    device.manufacturerName = GetStrProp(env, deviceObj, "manufacturerName");
    device.productName = GetStrProp(env, deviceObj, "productName");
    device.serialNumber = GetStrProp(env, deviceObj, "serialNumber");
    device.version = GetStrProp(env, deviceObj, "version");
    return device;
}

static void ParseDeviceConfigsFromNapi(napi_env env, napi_value deviceObj,
                                       OhosUsbDevice& device) {
    ForEachPropElem(env, deviceObj, "configs", [&](napi_value configObj) {
        OhosUsbConfiguration config;
        config.configurationValue = GetIntProp(env, configObj, "configurationValue");
        config.maxPower = GetIntProp(env, configObj, "maxPower");
        ForEachPropElem(env, configObj, "interfaces", [&](napi_value ifaceObj) {
            OhosUsbInterface iface;
            iface.id = GetIntProp(env, ifaceObj, "id");
            iface.alternateSetting = GetIntProp(env, ifaceObj, "alternateSetting");
            iface.interfaceClass = GetIntProp(env, ifaceObj, "interfaceClass");
            iface.interfaceSubClass = GetIntProp(env, ifaceObj, "interfaceSubClass");
            iface.interfaceProtocol = GetIntProp(env, ifaceObj, "interfaceProtocol");
            iface.interfaceName = GetStrProp(env, ifaceObj, "interfaceName");
            ForEachPropElem(env, ifaceObj, "endpoints", [&](napi_value epObj) {
                OhosUsbEndpoint ep;
                ep.address = GetIntProp(env, epObj, "address");
                ep.attributes = GetIntProp(env, epObj, "attributes");
                ep.maxPacketSize = GetIntProp(env, epObj, "maxPacketSize");
                ep.interval = GetIntProp(env, epObj, "interval");
                iface.endpoints.push_back(ep);
            });
            config.interfaces.push_back(iface);
        });
        device.configs.push_back(config);
    });
}

static bool IsDuplicateDevice(const std::vector<OhosUsbDevice>& devices,
                              const OhosUsbDevice& candidate) {
    return std::find_if(devices.begin(), devices.end(),
                        [&candidate](const OhosUsbDevice& d) {
                            return d.name == candidate.name &&
                                   d.busNum == candidate.busNum &&
                                   d.devAddr == candidate.devAddr;
                        }) != devices.end();
}

std::vector<OhosUsbDevice> ArktsUsbAdapter::RequestDevices(napi_env env)
{
    if (!env) {
        env = GetEnv();
    }

    napi_handle_scope scope = nullptr;
    if (napi_open_handle_scope(env, &scope) != napi_ok || !scope) {
        LOG(ERROR) << "RequestDevices failed - cannot open handle scope";
        return {};
    }

    napi_value usbModule = LoadUsbModule(env);
    napi_value getDevicesFn = GetFn(env, usbModule, "getDevices");
    napi_value result = nullptr;
    if (!getDevicesFn ||
        napi_call_function(env, usbModule, getDevicesFn, 0, nullptr, &result) != napi_ok ||
        !result) {
        LOG(ERROR) << "RequestDevices failed - cannot get devices";
        napi_close_handle_scope(env, scope);
        return {};
    }

    std::vector<OhosUsbDevice> current_devices;

    ForEachArrayElem(env, result, [&](napi_value deviceObj) {
        OhosUsbDevice device = ParseDeviceFromNapi(env, deviceObj);
        ParseDeviceConfigsFromNapi(env, deviceObj, device);

        if (IsHostController(device.name, device.productName)) {
            return;
        }
        if (IsDuplicateDevice(current_devices, device)) {
            return;
        }
        current_devices.push_back(device);
    });

    napi_close_handle_scope(env, scope);
    return current_devices;
}

static napi_value FindDeviceByBusDev(napi_env env, int busNum, int devAddr)
{
    napi_value usbModule = LoadUsbModule(env);
    napi_value getDevicesFn = GetFn(env, usbModule, "getDevices");
    napi_value result = nullptr;
    if (!getDevicesFn ||
        napi_call_function(env, usbModule, getDevicesFn, 0, nullptr, &result) != napi_ok ||
        !result) {
        return nullptr;
    }
    napi_value found = nullptr;
    ForEachArrayElem(env, result, [&](napi_value deviceObj) {
        if (!found && GetIntProp(env, deviceObj, "busNum") == busNum &&
            GetIntProp(env, deviceObj, "devAddr") == devAddr) {
            found = deviceObj;
        }
    });
    return found;
}

OhosUsbPipe ArktsUsbAdapter::ConnectDevice(napi_env env, int busNum, int devAddr)
{
    OhosUsbPipe pipe = {0, 0, 0};
    if (!env) {
        env = GetEnv();
    }

    napi_handle_scope scope = nullptr;
    if (napi_open_handle_scope(env, &scope) != napi_ok) {
        LOG(ERROR) << "ConnectDevice failed - cannot open handle scope";
        return pipe;
    }

    napi_value deviceObj = FindDeviceByBusDev(env, busNum, devAddr);
    napi_value usbModule = LoadUsbModule(env);
    napi_value connectFn = GetFn(env, usbModule, "connectDevice");
    napi_value result = nullptr;
    napi_status status = napi_generic_failure;
    if (!deviceObj) {
        LOG(ERROR) << "ConnectDevice failed - device not found";
    } else if (!connectFn) {
        LOG(ERROR) << "ConnectDevice failed - cannot load usbManager";
    } else {
        status = napi_call_function(env, usbModule, connectFn, 1, &deviceObj, &result);
    }
    if (status == napi_ok && result) {
        pipe.busNum = GetIntProp(env, result, "busNum");
        pipe.devAddr = GetIntProp(env, result, "devAddr");
        pipe.interfaceId = GetIntProp(env, result, "interfaceId");
    }
    napi_close_handle_scope(env, scope);
    return pipe;
}

int ArktsUsbAdapter::ClosePipe(napi_env env, const OhosUsbPipe& pipe)
{
    if (!env) {
        env = GetEnv();
    }

    napi_handle_scope scope = nullptr;
    if (napi_open_handle_scope(env, &scope) != napi_ok) {
        return -1;
    }

    napi_value usbModule = LoadUsbModule(env);
    napi_value closePipeFn = GetFn(env, usbModule, "closePipe");
    napi_value pipeObj = nullptr;
    napi_create_object(env, &pipeObj);
    SetIntProp(env, pipeObj, "busNum", pipe.busNum);
    SetIntProp(env, pipeObj, "devAddr", pipe.devAddr);
    SetIntProp(env, pipeObj, "interfaceId", pipe.interfaceId);

    napi_value result = nullptr;
    int ret = -1;
    if (closePipeFn && pipeObj &&
        napi_call_function(env, usbModule, closePipeFn, 1, &pipeObj, &result) == napi_ok &&
        result) {
        napi_get_value_int32(env, result, &ret);
    }
    napi_close_handle_scope(env, scope);
    return ret;
}

static int JsonInt(const Json::Value& v, const char* key) {
    return v.isMember(key) && v[key].isInt() ? v[key].asInt() : 0;
}
static std::string JsonStr(const Json::Value& v, const char* key) {
    return v.isMember(key) && v[key].isString() ? v[key].asString() : std::string();
}

static OhosUsbEndpoint ParseEndpointFromJson(const Json::Value& epVal,
                                             int interfaceId) {
    OhosUsbEndpoint ep;
    ep.address = JsonInt(epVal, "address");
    ep.attributes = JsonInt(epVal, "attributes");
    ep.maxPacketSize = JsonInt(epVal, "maxPacketSize");
    ep.interval = JsonInt(epVal, "interval");
    // Derive direction/number/type from address/attributes (OHOS JSON may
    // not carry them explicitly).
    ep.direction = (ep.address & 0x80) ? 1 : 0;
    ep.number = ep.address & 0x0F;
    ep.type = ep.attributes & 0x03;
    ep.interfaceId = interfaceId;
    return ep;
}

static const Json::Value& JsonArr(const Json::Value& v, const char* key) {
    static const Json::Value kEmpty;
    return v.isMember(key) && v[key].isArray() ? v[key] : kEmpty;
}

static OhosUsbInterface ParseInterfaceFromJson(const Json::Value& ifaceVal) {
    OhosUsbInterface iface;
    iface.id = JsonInt(ifaceVal, "id");
    iface.alternateSetting = JsonInt(ifaceVal, "alternateSetting");
    iface.interfaceClass = JsonInt(ifaceVal, "clazz");
    iface.interfaceSubClass = JsonInt(ifaceVal, "subClass");
    iface.interfaceProtocol = JsonInt(ifaceVal, "protocol");
    iface.interfaceName = JsonStr(ifaceVal, "name");
    for (const auto& epVal : JsonArr(ifaceVal, "endpoints")) {
        iface.endpoints.push_back(ParseEndpointFromJson(epVal, iface.id));
    }
    return iface;
}

static OhosUsbConfiguration ParseConfigFromJson(const Json::Value& cfgVal) {
    OhosUsbConfiguration cfg;
    cfg.configurationValue = JsonInt(cfgVal, "id");
    cfg.maxPower = JsonInt(cfgVal, "maxPower");
    for (const auto& ifaceVal : JsonArr(cfgVal, "interfaces")) {
        cfg.interfaces.push_back(ParseInterfaceFromJson(ifaceVal));
    }
    return cfg;
}

static bool ParseOhosUsbDeviceFromJson(const std::string& json_str,
                                       OhosUsbDevice& out) {
    Json::CharReaderBuilder builder;
    std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
    Json::Value root;
    std::string errs;
    if (!reader->parse(json_str.c_str(),
                       json_str.c_str() + json_str.size(), &root, &errs)) {
        LOG(ERROR) << "ParseOhosUsbDeviceFromJson parse error: " << errs;
        return false;
    }

    out.busNum = JsonInt(root, "busNum");
    out.devAddr = JsonInt(root, "devAddress");
    out.vendorId = JsonInt(root, "vendorId");
    out.productId = JsonInt(root, "productId");
    out.name = JsonStr(root, "name");
    out.manufacturerName = JsonStr(root, "manufacturerName");
    out.productName = JsonStr(root, "productName");
    out.version = JsonStr(root, "version");
    out.serialNumber = JsonStr(root, "serial");
    out.deviceClass = JsonInt(root, "clazz");
    out.deviceSubClass = JsonInt(root, "subClass");
    out.deviceProtocol = JsonInt(root, "protocol");
    out.configs.clear();
    for (const auto& cfgVal : JsonArr(root, "configs")) {
        out.configs.push_back(ParseConfigFromJson(cfgVal));
    }
    return true;
}

// OHOS common event callback invoked when a USB device is attached or detached.
static void OnUsbCommonEvent(const CommonEvent_RcvData* data) {
    if (data == nullptr) {
        return;
    }
    const char* event_name = OH_CommonEvent_GetEventFromRcvData(data);
    if (event_name == nullptr) {
        return;
    }
    bool is_attach = strcmp(event_name, COMMON_EVENT_USB_DEVICE_ATTACHED) == 0;
    if (!is_attach && strcmp(event_name, COMMON_EVENT_USB_DEVICE_DETACHED) != 0) {
        LOG(ERROR) << "OnUsbCommonEvent unexpected event: " << event_name;
        return;
    }

    const char* data_str = OH_CommonEvent_GetDataStrFromRcvData(data);
    std::string device_json = data_str ? std::string(data_str) : std::string();

    OhosUsbDevice device;
    if (!ParseOhosUsbDeviceFromJson(device_json, device)) {
        LOG(ERROR) << "OnUsbCommonEvent failed to parse device JSON";
        return;
    }
    if (IsHostController(device.name, device.productName)) {
        return;
    }

    UsbDeviceEventCallback callback;
    {
        std::lock_guard<std::mutex> lock(g_usb_event_mutex);
        callback = is_attach ? g_on_attached : g_on_detached;
    }
    if (callback) {
        callback(device);
    } else {
        LOG(WARNING) << "OnUsbCommonEvent no callback registered";
    }
}

void ArktsUsbAdapter::RegisterDeviceEventCallbacks(
    UsbDeviceEventCallback on_attached,
    UsbDeviceEventCallback on_detached) {
    {
        std::lock_guard<std::mutex> lock(g_usb_event_mutex);
        g_on_attached = std::move(on_attached);
        g_on_detached = std::move(on_detached);
    }

    if (g_usb_subscriber != nullptr) {
        return;
    }

    const char* events[] = {COMMON_EVENT_USB_DEVICE_ATTACHED,
                            COMMON_EVENT_USB_DEVICE_DETACHED};
    int count = static_cast<int>(sizeof(events) / sizeof(events[0]));
    g_usb_sub_info = OH_CommonEvent_CreateSubscribeInfo(events, count);
    g_usb_subscriber =
        g_usb_sub_info ? OH_CommonEvent_CreateSubscriber(g_usb_sub_info, OnUsbCommonEvent)
                       : nullptr;
    CommonEvent_ErrCode ret = COMMONEVENT_ERR_OK;
    if (g_usb_subscriber != nullptr) {
        ret = OH_CommonEvent_Subscribe(g_usb_subscriber);
    } else {
        LOG(ERROR) << "RegisterDeviceEventCallbacks CreateSubscriber fail";
    }
    if (ret == COMMONEVENT_ERR_OK && g_usb_subscriber != nullptr) {
        return;
    }
    if (ret != COMMONEVENT_ERR_OK) {
        LOG(ERROR) << "RegisterDeviceEventCallbacks Subscribe fail ret=" << ret;
    }
    if (g_usb_subscriber != nullptr) {
        OH_CommonEvent_DestroySubscriber(g_usb_subscriber);
        g_usb_subscriber = nullptr;
    }
    if (g_usb_sub_info != nullptr) {
        OH_CommonEvent_DestroySubscribeInfo(g_usb_sub_info);
        g_usb_sub_info = nullptr;
    }
}

void ArktsUsbAdapter::UnregisterDeviceEventCallbacks() {
    {
        std::lock_guard<std::mutex> lock(g_usb_event_mutex);
        g_on_attached = nullptr;
        g_on_detached = nullptr;
    }

    if (g_usb_subscriber != nullptr) {
        CommonEvent_ErrCode ret = OH_CommonEvent_UnSubscribe(g_usb_subscriber);
        if (ret != COMMONEVENT_ERR_OK) {
            LOG(ERROR) << "UnregisterDeviceEventCallbacks UnSubscribe fail ret="
                       << ret;
        }
        OH_CommonEvent_DestroySubscriber(g_usb_subscriber);
        g_usb_subscriber = nullptr;
    }
    if (g_usb_sub_info != nullptr) {
        OH_CommonEvent_DestroySubscribeInfo(g_usb_sub_info);
        g_usb_sub_info = nullptr;
    }
}

struct PromiseContext {
    std::mutex mutex;
    bool done = false;
    int result = -1;           // resolve value (bool as 0/1, byte count)
    std::string errorMessage;  // rejection reason, for logging
};

namespace {
constexpr int kMaxArkRuntimes = 8;
std::mutex g_runtime_slot_mutex;
std::condition_variable g_runtime_slot_cv;
int g_live_ark_runtimes = 0;

class ScopedArkRuntimeSlot {
public:
    ScopedArkRuntimeSlot() {
        std::unique_lock<std::mutex> lock(g_runtime_slot_mutex);
        g_runtime_slot_cv.wait(lock, [] { return g_live_ark_runtimes < kMaxArkRuntimes; });
        ++g_live_ark_runtimes;
    }
    ~ScopedArkRuntimeSlot() {
        {
            std::lock_guard<std::mutex> lock(g_runtime_slot_mutex);
            --g_live_ark_runtimes;
        }
        g_runtime_slot_cv.notify_one();
    }
    ScopedArkRuntimeSlot(const ScopedArkRuntimeSlot&) = delete;
    ScopedArkRuntimeSlot& operator=(const ScopedArkRuntimeSlot&) = delete;
};
}  // namespace

static void* GetPromiseCbData(napi_env env, napi_callback_info info,
                              size_t* argc, napi_value* argv) {
    void* data = nullptr;
    if (napi_get_cb_info(env, info, argc, argv, nullptr, &data) != napi_ok) {
        return nullptr;
    }
    return data;
}

static napi_value OnPromiseResolve(napi_env env, napi_callback_info info)
{
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    auto* context = static_cast<PromiseContext*>(
        GetPromiseCbData(env, info, &argc, argv));
    int value = -1;
    if (context && argc >= 1 && argv[0]) {
        int32_t i = -1;
        bool b = false;
        if (napi_get_value_int32(env, argv[0], &i) == napi_ok) {
            value = i;
        } else if (napi_get_value_bool(env, argv[0], &b) == napi_ok) {
            value = b ? 1 : 0;
        }
    }
    if (context) {
        std::lock_guard<std::mutex> lock(context->mutex);
        context->result = value;
        context->done = true;
    }
    return nullptr;
}

// Generic .then(undefined, reject) callback: pulls the Error .message (or
// string value) for logging and records the rejection as result -1.
static napi_value OnPromiseReject(napi_env env, napi_callback_info info)
{
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    auto* context = static_cast<PromiseContext*>(
        GetPromiseCbData(env, info, &argc, argv));
    if (!context) {
        return nullptr;
    }
    std::string message;
    if (argc >= 1 && argv[0]) {
        // The rejection reason is usually an Error object; pull out its
        // .message property, or fall back to its string value.
        napi_value prop = nullptr;
        napi_value messageVal = argv[0];
        if (napi_get_named_property(env, argv[0], "message", &prop) == napi_ok && prop) {
            messageVal = prop;
        }
        char buf[512] = {0};
        size_t len = 0;
        if (napi_get_value_string_utf8(env, messageVal, buf, sizeof(buf), &len) == napi_ok) {
            message.assign(buf, len);
        }
    }
    {
        std::lock_guard<std::mutex> lock(context->mutex);
        context->result = -1;
        context->errorMessage = message;
        context->done = true;
    }
    return nullptr;
}

static napi_value BuildUint8Array(napi_env env, void** bufferData,
                                  const std::vector<uint8_t>& data) {
    napi_value bufferVal = nullptr;
    if (napi_create_arraybuffer(env, data.size(), bufferData, &bufferVal) != napi_ok) {
        return nullptr;
    }
    if (*bufferData && !data.empty()) {
        errno_t err = memcpy_s(*bufferData, data.size(), data.data(), data.size());
        if (err != EOK) {
            LOG(ERROR) << "BuildUint8Array memcpy_s failed, err=" << err;
            return nullptr;
        }
    }
    napi_value arrayVal = nullptr;
    if (napi_create_typedarray(env, napi_uint8_array, data.size(),
                               bufferVal, 0, &arrayVal) != napi_ok) {
        return nullptr;
    }
    return arrayVal;
}

static void SetUint8ArrayProp(napi_env env, napi_value obj, const char* name,
                              void** bufferData, const std::vector<uint8_t>& data) {
    napi_value arrayVal = BuildUint8Array(env, bufferData, data);
    if (arrayVal) {
        napi_set_named_property(env, obj, name, arrayVal);
    }
}

static bool AttachPromiseCallbacks(napi_env workerEnv, napi_value promise,
                                   PromiseContext* context) {
    napi_value thenFn = nullptr;
    napi_value resolveCb = nullptr;
    napi_value rejectCb = nullptr;
    napi_value thenResult = nullptr;
    if (napi_get_named_property(workerEnv, promise, "then", &thenFn) != napi_ok ||
        napi_create_function(workerEnv, "resolve", NAPI_AUTO_LENGTH,
                             OnPromiseResolve, context, &resolveCb) != napi_ok ||
        napi_create_function(workerEnv, "reject", NAPI_AUTO_LENGTH,
                             OnPromiseReject, context, &rejectCb) != napi_ok) {
        return false;
    }
    napi_value cbArgs[2] = {resolveCb, rejectCb};
    return napi_call_function(workerEnv, promise, thenFn, 2, cbArgs,
                              &thenResult) == napi_ok;
}

static void PumpUntilPromiseSettled(const char* tag, napi_env workerEnv,
                                    PromiseContext* context) {
    constexpr auto kTimeout = std::chrono::seconds(60);
    constexpr auto kPumpInterval = std::chrono::milliseconds(10);
    const auto start = std::chrono::steady_clock::now();
    bool done = false;
    while (!done) {
        napi_run_event_loop(workerEnv, napi_event_mode_nowait);
        {
            std::lock_guard<std::mutex> lock(context->mutex);
            done = context->done;
        }
        if (done) {
            break;
        }
        if (std::chrono::steady_clock::now() - start > kTimeout) {
            LOG(ERROR) << tag << " timed out waiting for promise";
            break;
        }
        std::this_thread::sleep_for(kPumpInterval);
    }
}

static void TakePromiseResult(PromiseContext* context, int& result,
                              std::string& errorMessage) {
    std::lock_guard<std::mutex> lock(context->mutex);
    result = context->result;
    errorMessage = context->errorMessage;
}

static void ReportPromiseFailure(
    std::function<void(int, std::string&, std::vector<uint8_t>&)>& finish) {
    if (finish) {
        int r = -1;
        std::string m;
        std::vector<uint8_t> b;
        finish(r, m, b);
    }
}

struct PromiseRunState {
    const char* tag = nullptr;
    napi_env workerEnv = nullptr;
    napi_handle_scope scope = nullptr;
    PromiseContext* context = nullptr;  // owned by the run
    void* bufferData = nullptr;         // setup-provided arraybuffer data
    size_t bufferLength = 0;
};

static bool SetupPromiseInScope(
    PromiseRunState& state,
    std::function<napi_value(napi_env, napi_value, void**)>& setup) {
    if (!state.scope) {
        return false;
    }
    napi_value usbModule = LoadUsbModule(state.workerEnv);
    if (!usbModule) {
        LOG(ERROR) << state.tag << " failed - cannot load usbManager";
        return false;
    }
    void* data = nullptr;
    napi_value promise = setup(state.workerEnv, usbModule, &data);
    state.bufferData = data;
    if (!promise) {
        return false;
    }
    return AttachPromiseCallbacks(state.workerEnv, promise, state.context);
}

static void CollectResultAndTeardownRuntime(
    PromiseRunState& state, int result, std::vector<uint8_t>& received) {
    if (result >= 0 && state.bufferData && state.bufferLength > 0) {
        size_t count = std::min(static_cast<size_t>(result), state.bufferLength);
        received.assign(static_cast<const uint8_t*>(state.bufferData),
                        static_cast<const uint8_t*>(state.bufferData) + count);
    }
    if (state.scope) {
        napi_close_handle_scope(state.workerEnv, state.scope);
        state.scope = nullptr;
    }
    if (!state.context->done) {
        LOG(ERROR) << state.tag << " ark runtime leaked: promise did not settle";
    } else {
        napi_destroy_ark_runtime(&state.workerEnv);
    }
    delete state.context;
    state.context = nullptr;
}

static void RunPromiseOnWorker(
    const char* tag,
    std::function<napi_value(napi_env, napi_value /*usbModule*/,
                             void** /*out_buffer_data*/)> setup,
    size_t buffer_length,
    std::function<void(int, std::string&, std::vector<uint8_t>&)> finish) {
    ScopedArkRuntimeSlot runtime_slot;
    PromiseRunState state;
    state.tag = tag;
    state.bufferLength = buffer_length;
    if (napi_create_ark_runtime(&state.workerEnv) != napi_ok ||
        !state.workerEnv) {
        LOG(ERROR) << tag << " failed - cannot create ark runtime";
        ReportPromiseFailure(finish);
        return;
    }

    state.context = new PromiseContext();
    if (napi_open_handle_scope(state.workerEnv, &state.scope) != napi_ok ||
        !SetupPromiseInScope(state, setup)) {
        LOG(ERROR) << tag << " failed - cannot set up promise";
        std::vector<uint8_t> discarded;
        CollectResultAndTeardownRuntime(state, -1, discarded);
        ReportPromiseFailure(finish);
        return;
    }

    PumpUntilPromiseSettled(tag, state.workerEnv, state.context);

    int result = -1;
    std::string errorMessage;
    TakePromiseResult(state.context, result, errorMessage);
    if (result < 0) {
        LOG(ERROR) << tag << " done, failed, message=" << errorMessage;
    }

    std::vector<uint8_t> received;
    CollectResultAndTeardownRuntime(state, result, received);
    if (finish) {
        finish(result, errorMessage, received);
    }
}

static void RunPromiseAsync(
    const char* tag,
    std::function<napi_value(napi_env, napi_value /*usbModule*/,
                             void** /*out_buffer_data*/)> setup,
    size_t buffer_length,
    std::function<void(int, std::string&, std::vector<uint8_t>&)> finish) {
    std::thread([tag, setup = std::move(setup), buffer_length,
                 finish = std::move(finish)]() {
        RunPromiseOnWorker(tag, std::move(setup), buffer_length,
                           std::move(finish));
    }).detach();
}

void ArktsUsbAdapter::RequestRightAsync(napi_env env, const std::string& deviceName,
                                        std::function<void(bool)> callback)
{
    RunPromiseAsync(
        "RequestRightAsync",
        [deviceName](napi_env workerEnv, napi_value usbModule, void**) -> napi_value {
            napi_value requestRightFn = GetFn(workerEnv, usbModule, "requestRight");
            napi_value deviceNameVal = nullptr;
            if (!requestRightFn ||
                napi_create_string_utf8(workerEnv, deviceName.c_str(),
                                        deviceName.size(), &deviceNameVal) != napi_ok) {
                return nullptr;
            }
            napi_value promise = nullptr;
            napi_call_function(workerEnv, usbModule, requestRightFn, 1,
                               &deviceNameVal, &promise);
            return promise;
        },
        0,
        [callback = std::move(callback)](int result, std::string&, std::vector<uint8_t>&) {
            if (callback) {
                callback(result == 1);
            }
        });
}

void ArktsUsbAdapter::HasRightAsync(napi_env env, const std::string& deviceName,
                                    std::function<void(bool)> callback)
{
    std::thread([deviceName, callback = std::move(callback)]() {
        napi_env workerEnv = nullptr;
        if (napi_create_ark_runtime(&workerEnv) != napi_ok || !workerEnv) {
            LOG(ERROR) << "HasRightAsync failed - cannot create ark runtime";
            if (callback) {
                callback(false);
            }
            return;
        }
        bool hasRight = false;
        napi_handle_scope scope = nullptr;
        if (napi_open_handle_scope(workerEnv, &scope) == napi_ok && scope) {
            napi_value usbModule = LoadUsbModule(workerEnv);
            napi_value hasRightFn = GetFn(workerEnv, usbModule, "hasRight");
            napi_value deviceNameVal = nullptr;
            if (usbModule && hasRightFn &&
                napi_create_string_utf8(workerEnv, deviceName.c_str(),
                                        deviceName.size(), &deviceNameVal) == napi_ok) {
                napi_value result = nullptr;
                if (napi_call_function(workerEnv, usbModule, hasRightFn, 1,
                                       &deviceNameVal, &result) == napi_ok && result) {
                    napi_get_value_bool(workerEnv, result, &hasRight);
                }
            }
            napi_close_handle_scope(workerEnv, scope);
        }
        napi_destroy_ark_runtime(&workerEnv);
        if (callback) {
            callback(hasRight);
        }
    }).detach();
}

void ArktsUsbAdapter::BulkTransferAsync(
    napi_env env, const Bulk& transfer,
    std::function<void(int, std::vector<uint8_t>)> callback)
{
    RunPromiseAsync(
        "BulkTransferAsync",
        [transfer](napi_env workerEnv, napi_value usbModule,
                   void** bufferData) -> napi_value {
            napi_value bulkTransferFn = GetFn(workerEnv, usbModule, "bulkTransfer");
            if (!bulkTransferFn) {
                return nullptr;
            }
            const OhosUsbPipe& pipe = transfer.pipe;
            napi_value pipeObj = BuildPipeObj(workerEnv, pipe, pipe.interfaceId);
            napi_value endpointObj = nullptr;
            napi_create_object(workerEnv, &endpointObj);
            SetIntProp(workerEnv, endpointObj, "address", transfer.endpointAddr);
            SetIntProp(workerEnv, endpointObj, "direction", transfer.direction);
            SetIntProp(workerEnv, endpointObj, "interfaceId", pipe.interfaceId);
            napi_value arrayVal = BuildUint8Array(workerEnv, bufferData, transfer.data);
            napi_value args[4] = {pipeObj, endpointObj, arrayVal, nullptr};
            napi_create_int32(workerEnv, transfer.timeout, &args[3]);
            napi_value promise = nullptr;
            napi_call_function(workerEnv, usbModule, bulkTransferFn, 4, args, &promise);
            return promise;
        },
        transfer.data.size(),
        [callback = std::move(callback)](int result, std::string&,
                                         std::vector<uint8_t>& received) {
            if (callback) {
                callback(result, std::move(received));
            }
        });
}

void ArktsUsbAdapter::ControlTransferAsync(
    napi_env env, const Control& transfer,
    std::function<void(int, std::vector<uint8_t>)> callback)
{
    RunPromiseAsync(
        "ControlTransferAsync",
        [transfer](napi_env workerEnv, napi_value usbModule,
                   void** bufferData) -> napi_value {
            napi_value controlTransferFn = GetFn(workerEnv, usbModule, "usbControlTransfer");
            if (!controlTransferFn) {
                return nullptr;
            }
            const OhosUsbPipe& pipe = transfer.pipe;
            napi_value pipeObj = BuildPipeObj(workerEnv, pipe, pipe.interfaceId);
            napi_value reqParamsObj = nullptr;
            napi_create_object(workerEnv, &reqParamsObj);
            SetIntProp(workerEnv, reqParamsObj, "bmRequestType", transfer.bmRequestType);
            SetIntProp(workerEnv, reqParamsObj, "bRequest", transfer.bRequest);
            SetIntProp(workerEnv, reqParamsObj, "wValue", transfer.wValue);
            SetIntProp(workerEnv, reqParamsObj, "wIndex", transfer.wIndex);
            SetIntProp(workerEnv, reqParamsObj, "wLength",
                       static_cast<int>(transfer.data.size()));
            if (!transfer.data.empty()) {
                SetUint8ArrayProp(workerEnv, reqParamsObj, "data", bufferData,
                                  transfer.data);
            }

            napi_value args[3] = {pipeObj, reqParamsObj, nullptr};
            napi_value promise = nullptr;
            napi_call_function(workerEnv, usbModule, controlTransferFn, 3, args, &promise);
            return promise;
        },
        transfer.data.size(),
        [callback = std::move(callback)](int result, std::string&,
                                         std::vector<uint8_t>& received) {
            if (callback) {
                callback(result, std::move(received));
            }
        });
}

static int CallIfaceFnSync(const char* tag, const OhosUsbPipe& pipe,
                           const OhosUsbInterface& iface, const char* fnName) {
    napi_env env = GetEnv();
    napi_handle_scope scope = nullptr;
    if (napi_open_handle_scope(env, &scope) != napi_ok || !scope) {
        return -1;
    }
    napi_value usbModule = LoadUsbModule(env);
    napi_value fn = GetFn(env, usbModule, fnName);
    napi_value result = nullptr;
    napi_status status = napi_generic_failure;
    if (usbModule && fn) {
        napi_value args[2] = {BuildPipeObj(env, pipe, iface.id),
                              BuildIfaceObj(env, pipe, iface)};
        status = napi_call_function(env, usbModule, fn, 2, args, &result);
    }
    napi_close_handle_scope(env, scope);
    if (status == napi_ok && result) {
        int ret = -1;
        napi_get_value_int32(env, result, &ret);
        return ret;
    }
    bool hasPending = false;
    napi_is_exception_pending(env, &hasPending);
    napi_value exception = nullptr;
    napi_get_and_clear_last_exception(env, &exception);
    LOG(ERROR) << tag << " failed - status=" << status
               << " pending=" << hasPending;
    return -1;
}

int ArktsUsbAdapter::ClaimInterface(napi_env env, const OhosUsbPipe& pipe, const OhosUsbInterface& iface)
{
    return CallIfaceFnSync("ClaimInterface", pipe, iface, "claimInterface");
}

int ArktsUsbAdapter::ReleaseInterface(napi_env env, const OhosUsbPipe& pipe, const OhosUsbInterface& iface)
{
    return CallIfaceFnSync("ReleaseInterface", pipe, iface, "releaseInterface");
}
