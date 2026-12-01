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
#include "arkweb/chromium_ext/chrome/browser/usb/arkweb_usb_delegate.h"
#include "arkweb/chromium_ext/chrome/browser/usb/arkweb_usb_device_impl.h"
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include "arkweb/ohos_adapter_ndk/arkts_adapter/arkts_usb_adapter.h"
#include "base/functional/callback.h"
#include "base/no_destructor.h"
#include "base/strings/utf_string_conversions.h"
#include "base/synchronization/lock.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/ohos_cef_ext/include/arkweb_browser_ext.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/render_frame_host.h"
#include "nweb_device_permission_handler_delegate.h"
#include "services/device/public/cpp/usb/usb_utils.h"
#include "services/device/public/mojom/usb_device.mojom.h"
#include "third_party/blink/public/mojom/usb/web_usb_service.mojom.h"
#include "url/origin.h"
#include "base/json/json_reader.h"
#include "base/values.h"
namespace arkweb {
namespace {
constexpr int32_t kUsbHardwareType = static_cast<int32_t>( OHOS::NWeb::NWebDevicePermissionHardwareType::USB);
constexpr int32_t kGuardPolicyDefault = static_cast<int32_t>(OHOS::NWeb::NWebDeviceGuardPolicy::DEFAULT);
constexpr int32_t kGuardPolicyBlocked = static_cast<int32_t>(OHOS::NWeb::NWebDeviceGuardPolicy::BLOCK);
constexpr size_t kMaxDeviceListSize = 256;
void OnDeviceGranted(const char* guid, int32_t nweb_id, void* context) {
  if (!guid || !context) {
    return;
  }
  auto* self = static_cast<ArkWebUsbDelegate*>(context);
  content::GetUIThreadTaskRunner({})->PostTask( FROM_HERE, base::BindOnce(
                     [](ArkWebUsbDelegate* delegate, std::string guid, int32_t nweb_id) {
                       delegate->GrantDevice(guid, nweb_id);
                       delegate->UnregisterActivePicker(nweb_id);
                     }, base::Unretained(self), std::string(guid), nweb_id));
}
class ArkWebUsbChooser : public content::UsbChooser {
 public:
  ArkWebUsbChooser() = default;
  ~ArkWebUsbChooser() override {}
};
void DeleteMojoCallback(void* ptr) {
  if (ptr) {
    using GetPermissionCallback = blink::mojom::WebUsbService::GetPermissionCallback;
    delete static_cast<GetPermissionCallback*>(ptr);
  }
}
uint16_t ParseVersion(const std::string& version) {
  if (version.empty()) {
    return 0;
  }
  unsigned int major = 0;
  unsigned int minor = 0;
  char dot = '\0';
  std::istringstream iss(version);
  const bool parsed = (iss >> major >> dot >> minor) && (dot == '.');
  if (parsed) {
    return static_cast<uint16_t>((major << 8) | minor);
  }
  return 0;
}
std::string MakeDeviceId(const OhosUsbDevice& dev) {
  return std::to_string(dev.vendorId) + ":" + std::to_string(dev.productId) + ":" + dev.serialNumber;
}
std::u16string ToUtf16Or(const std::string& value, const char16_t* fallback) {
  return value.empty() ? fallback : base::UTF8ToUTF16(value);
}
device::mojom::UsbConfigurationInfoPtr ConvertConfig( const OhosUsbConfiguration& ohosConfig) {
  auto config = device::mojom::UsbConfigurationInfo::New();
  config->configuration_value = static_cast<uint8_t>(ohosConfig.configurationValue);
  config->self_powered = false;
  config->remote_wakeup = false;
  config->maximum_power = static_cast<uint8_t>(ohosConfig.maxPower);
  for (const auto& ohosIface : ohosConfig.interfaces) {
    auto iface = device::mojom::UsbInterfaceInfo::New();
    iface->interface_number = static_cast<uint8_t>(ohosIface.id);
    auto alternate = device::mojom::UsbAlternateInterfaceInfo::New();
    alternate->alternate_setting = static_cast<uint8_t>(ohosIface.alternateSetting);
    alternate->class_code = static_cast<uint8_t>(ohosIface.interfaceClass);
    alternate->subclass_code = static_cast<uint8_t>(ohosIface.interfaceSubClass);
    alternate->protocol_code = static_cast<uint8_t>(ohosIface.interfaceProtocol);
    alternate->interface_name = ToUtf16Or(ohosIface.interfaceName, u"");
    for (const auto& ohosEp : ohosIface.endpoints) {
      auto ep = device::mojom::UsbEndpointInfo::New();
      ep->endpoint_number = static_cast<uint8_t>(ohosEp.address & 0x0F);
      ep->direction = (ohosEp.address & 0x80) ? device::mojom::UsbTransferDirection::INBOUND
                          : device::mojom::UsbTransferDirection::OUTBOUND;
      ep->type = static_cast<device::mojom::UsbTransferType>( ohosEp.attributes & 0x03);
      ep->packet_size = static_cast<uint16_t>(ohosEp.maxPacketSize);
      ep->synchronization_type = device::mojom::UsbSynchronizationType::NONE;
      ep->usage_type = device::mojom::UsbUsageType::DATA;
      ep->polling_interval = static_cast<uint8_t>(ohosEp.interval);
      alternate->endpoints.push_back(std::move(ep));
    }
    iface->alternates.push_back(std::move(alternate));
    config->interfaces.push_back(std::move(iface));
  }
  return config;
}
device::mojom::UsbDeviceInfoPtr ConvertDevice( const OhosUsbDevice& ohosDevice) {
  std::string guid = ohosDevice.name;
  uint16_t device_version = ParseVersion(ohosDevice.version);
  auto device_info = device::mojom::UsbDeviceInfo::New();
  device_info->guid = guid;
  device_info->bus_number = static_cast<uint32_t>(ohosDevice.busNum);
  device_info->port_number = 0;
  device_info->vendor_id = static_cast<uint16_t>(ohosDevice.vendorId);
  device_info->product_id = static_cast<uint16_t>(ohosDevice.productId);
  device_info->class_code = static_cast<uint8_t>(ohosDevice.deviceClass);
  device_info->subclass_code = static_cast<uint8_t>(ohosDevice.deviceSubClass);
  device_info->protocol_code = static_cast<uint8_t>(ohosDevice.deviceProtocol);
  device_info->usb_version_major = 0x02;
  device_info->usb_version_minor = 0x00;
  device_info->usb_version_subminor = 0x00;
  device_info->device_version_major = device_version >> 8;
  device_info->device_version_minor = (device_version >> 4) & 0x0F;
  device_info->device_version_subminor = device_version & 0x0F;
  device_info->manufacturer_name = ToUtf16Or(ohosDevice.manufacturerName, u"Unknown");
  device_info->product_name = ToUtf16Or(ohosDevice.productName, u"Unknown");
  device_info->serial_number = ToUtf16Or(ohosDevice.serialNumber, u"Unknown");
  if (!ohosDevice.configs.empty()) {
    device_info->active_configuration = static_cast<uint8_t>(ohosDevice.configs[0].configurationValue);
    for (const auto& ohosConfig : ohosDevice.configs) {
      device_info->configurations.push_back(ConvertConfig(ohosConfig));
    }
  } else {
    device_info->active_configuration = 1;
  }
  return device_info;
}
}  // namespace
ArkWebUsbDelegate* ArkWebUsbDelegate::instance_ = nullptr;
namespace {
std::vector<int32_t>& GetPendingInitialPermissionNWebIds() {
  static base::NoDestructor<std::vector<int32_t>> pending;
  return *pending;
}
base::Lock& GetGuardPolicyLock() {
  static base::NoDestructor<base::Lock> lock;
  return *lock;
}
std::map<std::tuple<int32_t, int32_t, bool>, int32_t>& GlobalGuardPolicies() {
  static base::NoDestructor< std::map<std::tuple<int32_t, int32_t, bool>, int32_t>> policies;
  return *policies;
}
std::map<std::tuple<int32_t, std::string, int32_t, bool>, int32_t>& PerOriginGuardPolicies() {
  static base::NoDestructor< std::map<std::tuple<int32_t, std::string, int32_t, bool>, int32_t>> policies;
  return *policies;
}
int32_t ResolveEffectiveGuardPolicy(int32_t nweb_id, int32_t hardware_type, const std::string& origin,
                                    bool is_incognito) {
  base::AutoLock lock(GetGuardPolicyLock());
  if (nweb_id < 0) {
    for (const auto& [key, policy] : PerOriginGuardPolicies()) {
      const auto& [key_nweb_id, key_origin, key_hw, key_incognito] = key;
      if (key_origin == origin && key_hw == hardware_type &&
          key_incognito == is_incognito && policy == kGuardPolicyBlocked) {
        return kGuardPolicyBlocked;
      }
    }
    for (const auto& [key, policy] : GlobalGuardPolicies()) {
      const auto& [key_nweb_id, key_hw, key_incognito] = key;
      if (key_hw == hardware_type && key_incognito == is_incognito && policy == kGuardPolicyBlocked) {
        return kGuardPolicyBlocked;
      }
    }
    return static_cast<int32_t>(OHOS::NWeb::NWebDeviceGuardPolicy::ASK);
  }
  auto it = PerOriginGuardPolicies().find( std::make_tuple(nweb_id, origin, hardware_type, is_incognito));
  if (it != PerOriginGuardPolicies().end() && it->second != kGuardPolicyDefault) {
    return it->second;
  }
  auto git = GlobalGuardPolicies().find({nweb_id, hardware_type, is_incognito});
  if (git != GlobalGuardPolicies().end()) {
    return git->second;
  }
  return static_cast<int32_t>(OHOS::NWeb::NWebDeviceGuardPolicy::ASK);
}
}  // namespace
ArkWebUsbDelegate::ArkWebUsbDelegate() {
  instance_ = this;
  ArktsUsbAdapter::RegisterDeviceEventCallbacks( [this](const OhosUsbDevice& dev) {
        content::GetUIThreadTaskRunner({})->PostTask( FROM_HERE, base::BindOnce(&ArkWebUsbDelegate::OnUsbDeviceAdded,
                           base::Unretained(this), dev));
      }, [this](const OhosUsbDevice& dev) {
        content::GetUIThreadTaskRunner({})->PostTask( FROM_HERE, base::BindOnce(&ArkWebUsbDelegate::OnUsbDeviceRemoved,
                           base::Unretained(this), dev));
      });
  if (!GetPendingInitialPermissionNWebIds().empty()) {
    std::vector<int32_t> pending = GetPendingInitialPermissionNWebIds();
    GetPendingInitialPermissionNWebIds().clear();
    for (int32_t nweb_id : pending) {
      NotifyInitialDevicePermissions(nweb_id);
    }
  }
}
ArkWebUsbDelegate::~ArkWebUsbDelegate() {
  ArktsUsbAdapter::UnregisterDeviceEventCallbacks();
  if (instance_ == this) instance_ = nullptr;
}
ArkWebUsbDelegate* ArkWebUsbDelegate::GetInstance() {
  return instance_;
}
bool ArkWebUsbDelegate::IsDeviceGranted(const std::string& guid) const {
  return IsGrantedByAnyNWeb(guid);
}
bool ArkWebUsbDelegate::IsGrantedByAnyNWeb(const std::string& guid) const {
  for (const auto& [nweb_id, state] : nweb_permissions_) {
    if (state.granted_guids.count(guid) > 0) {
      return true;
    }
  }
  return false;
}
bool ArkWebUsbDelegate::HasAnyOriginGrant(const std::string& guid) const {
  for (const auto& [nweb_id, state] : nweb_permissions_) {
    auto it = state.guid_origins.find(guid);
    if (it != state.guid_origins.end() && !it->second.empty()) {
      return true;
    }
  }
  return false;
}
int32_t ArkWebUsbDelegate::GetNWebIdForGuid(const std::string& guid) const {
  for (const auto& [nweb_id, state] : nweb_permissions_) {
    if (state.granted_guids.count(guid) > 0) {
      return nweb_id;
    }
  }
  return -1;
}
std::string ArkWebUsbDelegate::FindGuidForDeviceId( const std::string& device_id) const {
  for (const auto& [nweb_id, state] : nweb_permissions_) {
    auto it = state.device_id_to_guid.find(device_id);
    if (it != state.device_id_to_guid.end()) {
      return it->second;
    }
  }
  return std::string();
}
void ArkWebUsbDelegate::GrantDevice(const std::string& guid, int32_t nweb_id) {
  NWebPermissionState& state = nweb_permissions_[nweb_id];
  state.granted_guids.insert(guid);
  auto picker_origin_it = picker_request_origins_.find(nweb_id);
  if (picker_origin_it != picker_request_origins_.end() && !picker_origin_it->second.empty()) {
    state.guid_origins[guid].insert(picker_origin_it->second);
  }
  auto ohos_it = ohos_device_map_.find(guid);
  if (ohos_it != ohos_device_map_.end()) {
    state.device_id_to_guid[MakeDeviceId(ohos_it->second)] = guid;
  } else {
    LOG(WARNING) << "ArkWebUsbDelegate::GrantDevice guid=" << guid
                 << " not found in ohos_device_map_, cannot record stable id";
  }
}
void ArkWebUsbDelegate::RevokePermission(const std::string& guid) {
  if (guid.empty()) {
    nweb_permissions_.clear();
    picker_request_origins_.clear();
    return;
  }
  for (auto& [nweb_id, state] : nweb_permissions_) {
    state.granted_guids.erase(guid);
    state.guid_origins.erase(guid);
    for (auto it = state.device_id_to_guid.begin();
         it != state.device_id_to_guid.end();) {
      if (it->second == guid) {
        it = state.device_id_to_guid.erase(it);
      } else {
        ++it;
      }
    }
  }
}
void ArkWebUsbDelegate::RevokePermissionForOrigin(const std::string& guid, const std::string& origin) {
  if (guid.empty() || origin.empty()) {
    return;
  }
  for (auto& [nweb_id, state] : nweb_permissions_) {
    auto it = state.guid_origins.find(guid);
    if (it != state.guid_origins.end()) {
      it->second.erase(origin);
    }
  }
  if (!HasAnyOriginGrant(guid)) {
    RevokePermission(guid);
  }
}
void ArkWebUsbDelegate::RevokePermissionsForOrigin(const std::string& origin) {
  if (origin.empty()) {
    LOG(WARNING) << "ArkWebUsbDelegate::RevokePermissionsForOrigin: empty " "origin, nothing to do";
    return;
  }
  std::set<std::string> touched_guids;
  for (auto& [nweb_id, state] : nweb_permissions_) {
    for (auto it = state.guid_origins.begin();
         it != state.guid_origins.end();) {
      if (it->second.erase(origin) > 0) {
        touched_guids.insert(it->first);
      }
      if (it->second.empty()) {
        it = state.guid_origins.erase(it);
      } else {
        ++it;
      }
    }
  }
  for (const auto& guid : touched_guids) {
    if (!HasAnyOriginGrant(guid)) {
      RevokePermission(guid);
    }
  }
}
void ArkWebUsbDelegate::RefreshDeviceMap() {
  std::vector<OhosUsbDevice> ohosDevices = ArktsUsbAdapter::RequestDevices(nullptr);
  device_map_.clear();
  ohos_device_map_.clear();
  for (const auto& ohosDevice : ohosDevices) {
    auto device_info = ConvertDevice(ohosDevice);
    std::string guid = device_info->guid;
    ohos_device_map_[guid] = ohosDevice;
    device_map_[guid] = std::move(device_info);
  }
}
void ArkWebUsbDelegate::OnUsbDeviceAdded(const OhosUsbDevice& device) {
  auto device_info = ConvertDevice(device);
  std::string guid = device_info->guid;
  if (device_map_.find(guid) != device_map_.end()) {
    return;
  }
  ohos_device_map_[guid] = device;
  device_map_[guid] = device_info->Clone();
  for (int32_t nweb_id : GetAllNWebIds()) {
    NotifyDeviceListUpdated(nweb_id, OHOS::NWeb::NWebDeviceListUpdateAction::ADD, *device_info);
  }
  if (!IsGrantedByAnyNWeb(guid)) {
    std::string old_guid = FindGuidForDeviceId(MakeDeviceId(device));
    if (!old_guid.empty() && old_guid != guid) {
      MigrateGrantedDeviceGuid(old_guid, guid);
    }
  }
  if (IsGrantedByAnyNWeb(guid)) {
    for (auto& observer : observers_) {
      observer.OnDeviceAdded(*device_info);
    }
  }
}
void ArkWebUsbDelegate::MigrateGrantedDeviceGuid( const std::string& old_guid, const std::string& new_guid) {
  for (auto& [nweb_id, state] : nweb_permissions_) {
    if (state.granted_guids.erase(old_guid) > 0) {
      state.granted_guids.insert(new_guid);
    }
    auto oit = state.guid_origins.find(old_guid);
    if (oit != state.guid_origins.end()) {
      state.guid_origins[new_guid] = std::move(oit->second);
      state.guid_origins.erase(old_guid);
    }
  }
}
void ArkWebUsbDelegate::OnUsbDeviceRemoved(const OhosUsbDevice& device) {
  auto device_info = ConvertDevice(device);
  std::string guid = device_info->guid;
  device_map_.erase(guid);
  ohos_device_map_.erase(guid);
  for (int32_t nweb_id : GetAllNWebIds()) {
    NotifyDeviceListUpdated(nweb_id, OHOS::NWeb::NWebDeviceListUpdateAction::REMOVE, *device_info);
  }
  if (IsGrantedByAnyNWeb(guid)) {
    for (auto& observer : observers_) {
      observer.OnDeviceRemoved(*device_info);
    }
  }
}
void ArkWebUsbDelegate::RegisterActivePicker(int32_t nweb_id, const std::string& request_id) {
  active_picker_request_ids_[nweb_id] = request_id;
}
void ArkWebUsbDelegate::UnregisterActivePicker(int32_t nweb_id) {
  active_picker_request_ids_.erase(nweb_id);
  active_picker_wrappers_.erase(nweb_id);
}
void ArkWebUsbDelegate::UnregisterActivePicker(int32_t nweb_id, const std::string& request_id) {
  auto it = active_picker_request_ids_.find(nweb_id);
  if (it == active_picker_request_ids_.end() || it->second != request_id) {
    return;
  }
  active_picker_request_ids_.erase(it);
  active_picker_wrappers_.erase(nweb_id);
}
void ArkWebUsbDelegate::NotifyDeviceListUpdated( int32_t nweb_id, OHOS::NWeb::NWebDeviceListUpdateAction action,
    const device::mojom::UsbDeviceInfo& device_info) {
  auto picker_it = active_picker_request_ids_.find(nweb_id);
  if (picker_it == active_picker_request_ids_.end()) {
    return;
  }
  auto* handler = ::GetDevicePermissionHandlerDelegateForNWeb(nweb_id);
  if (!handler) {
    LOG(WARNING) << "ArkWebUsbDelegate::NotifyDeviceListUpdated no handler " "for nweb_id=" << nweb_id;
    return;
  }
  OHOS::NWeb::NWebDeviceListUpdateEvent event;
  event.request_id = picker_it->second;
  event.action = action;
  OHOS::NWeb::NWebDevicePermissionDeviceIdentifier di;
  di.vendor_id = static_cast<int32_t>(device_info.vendor_id);
  di.product_id = static_cast<int32_t>(device_info.product_id);
  di.device_key = device_info.guid;
  di.device_name = base::UTF16ToUTF8( device_info.product_name.value_or(u"Unknown"));
  event.devices.push_back(std::move(di));
  handler->NotifyDeviceListUpdated(nweb_id, event);
}
void ArkWebUsbDelegate::NotifyInitialDevicePermissionsOrDefer( int32_t nweb_id) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (instance_ != nullptr) {
    instance_->NotifyInitialDevicePermissions(nweb_id);
    return;
  }
  GetPendingInitialPermissionNWebIds().push_back(nweb_id);
}
void ArkWebUsbDelegate::NotifyInitialDevicePermissions(int32_t nweb_id) {
  auto* handler = ::GetDevicePermissionHandlerDelegateForNWeb(nweb_id);
  if (!handler) {
    return;
  }
  delegate_ever_set_ = true;
  RefreshDeviceMap();
  class InitialReplyBridge : public OHOS::NWeb::NWebPermissionOriginsResultCallback {
   public:
    InitialReplyBridge(ArkWebUsbDelegate* self, int32_t nweb_id) : self_(self), nweb_id_(nweb_id) {}
    ~InitialReplyBridge() override {
      if (!replied_) self_->OnInitialPermissionsReply(nweb_id_, "");
    }
    void OnReply(const std::string& config) override {
      replied_ = true;
      self_->OnInitialPermissionsReply(nweb_id_, config);
    }
   private:
    ArkWebUsbDelegate* self_;
    int32_t nweb_id_;
    bool replied_ = false;
  };
  handler->NotifyQueryDevicePermission( nweb_id, std::make_shared<InitialReplyBridge>(this, nweb_id));
}
void ArkWebUsbDelegate::FlushPendingGetDevicesCallbacks() {
  for (auto& cb : pending_get_devices_callbacks_) {
    GetDevices(nullptr, std::move(cb));
  }
  pending_get_devices_callbacks_.clear();
}
void ArkWebUsbDelegate::FlushPendingChooserRequests() {
  std::vector<PendingChooserRequest> pending = std::move(pending_chooser_requests_);
  pending_chooser_requests_.clear();
  for (auto& request : pending) {
    auto* frame = content::RenderFrameHost::FromID(request.frame_id);
    if (!frame) {
      std::move(request.callback).Run(nullptr);
      continue;
    }
    RunChooser(*frame, std::move(request.options), std::move(request.callback));
  }
}
std::string ArkWebUsbDelegate::ResolveStaleGuid( const std::string& guid, int32_t vendor_id, int32_t product_id) {
  if (ohos_device_map_.find(guid) != ohos_device_map_.end()) {
    return guid;
  }
  for (const auto& [attached_guid, ohos_dev] : ohos_device_map_) {
    if (ohos_dev.vendorId == vendor_id && ohos_dev.productId == product_id && ohos_dev.serialNumber.empty()) {
      return attached_guid;
    }
  }
  return guid;
}
void ArkWebUsbDelegate::ParseGuardPoliciesFromEntry( int32_t nweb_id, const base::Value::Dict& entry_dict,
    int32_t hw_type) {
  base::AutoLock lock(GetGuardPolicyLock());
  const auto* guard = entry_dict.FindDict("guard");
  if (!guard) {
    return;
  }
  int32_t global_policy = guard->FindInt("globalPolicy").value_or(-1);
  if (global_policy >= 0) {
    GlobalGuardPolicies()[{nweb_id, hw_type, false}] = global_policy;
  }
  const auto* site_policies = guard->FindList("sitePolicies");
  if (!site_policies) {
    return;
  }
  for (const auto& site : *site_policies) {
    if (!site.is_dict()) {
      continue;
    }
    const std::string* site_origin = site.GetDict().FindString("origin");
    int32_t site_policy = site.GetDict().FindInt("policy").value_or(-1);
    if (!site_origin || site_origin->empty() || site_policy < 0) {
      continue;
    }
    const bool site_incognito = site.GetDict().FindBool("incognito").value_or(false);
    PerOriginGuardPolicies()[std::make_tuple(nweb_id, *site_origin, hw_type, site_incognito)] = site_policy;
  }
}
void ArkWebUsbDelegate::ParsePermissionItem( int32_t nweb_id, const base::Value::Dict& perm) {
  const std::string* device_key_ptr = perm.FindString("deviceKey");
  std::string guid = device_key_ptr ? *device_key_ptr : "";
  int32_t vendor_id = perm.FindInt("vendorId").value_or(0);
  int32_t product_id = perm.FindInt("productId").value_or(0);
  const std::string* origin_ptr = perm.FindString("origin");
  std::string origin = origin_ptr ? *origin_ptr : "";
  guid = ResolveStaleGuid(guid, vendor_id, product_id);
  NWebPermissionState& state = nweb_permissions_[nweb_id];
  state.granted_guids.insert(guid);
  auto ohos_it = ohos_device_map_.find(guid);
  if (ohos_it != ohos_device_map_.end()) {
    state.device_id_to_guid[MakeDeviceId(ohos_it->second)] = guid;
  } else {
    std::string offline_id = std::to_string(vendor_id) + ":" + std::to_string(product_id) + ":";
    auto prev_it = state.device_id_to_guid.find(offline_id);
    if (prev_it != state.device_id_to_guid.end() && prev_it->second != guid) {
      LOG(WARNING) << "ParsePermissionItem: offline id " << offline_id << " already mapped to guid=" << prev_it->second
                   << "; overwriting with guid=" << guid;
    }
    state.device_id_to_guid[offline_id] = guid;
  }
  state.guid_origins[guid].insert(origin);
}
void ArkWebUsbDelegate::ResetDevicePermissionState(int32_t nweb_id) {
  nweb_permissions_.erase(nweb_id);
  ClearGuardPoliciesForNWeb(nweb_id);
}
void ArkWebUsbDelegate::OnInitialPermissionsReply( int32_t nweb_id, const std::string& config) {
  if (config.empty() || config == "null") {
    initial_permissions_received_ = true;
    FlushPendingGetDevicesCallbacks();
    FlushPendingChooserRequests();
    return;
  }
  auto parsed = base::JSONReader::Read(config, base::JSON_PARSE_RFC);
  if (!parsed || !parsed->is_list()) {
    LOG(WARNING) << "OnInitialPermissionsReply invalid JSON config";
    initial_permissions_received_ = true;
    FlushPendingGetDevicesCallbacks();
    FlushPendingChooserRequests();
    return;
  }
  ResetDevicePermissionState(nweb_id);
  for (const auto& entry : parsed->GetList()) {
    if (!entry.is_dict()) {
      continue;
    }
    if (entry.GetDict().FindInt("hardwareType").value_or(-1) != kUsbHardwareType) {
      continue;
    }
    ParseGuardPoliciesFromEntry(nweb_id, entry.GetDict(), kUsbHardwareType);
    const auto* perm_list = entry.GetDict().FindList("permissionList");
    if (!perm_list) {
      continue;
    }
    for (const auto& perm : *perm_list) {
      if (perm.is_dict()) {
        ParsePermissionItem(nweb_id, perm.GetDict());
      }
    }
  }
  initial_permissions_received_ = true;
  FlushPendingGetDevicesCallbacks();
  FlushPendingChooserRequests();
}
void ArkWebUsbDelegate::AdjustProtectedInterfaceClasses( content::BrowserContext* browser_context,
    const url::Origin& origin, content::RenderFrameHost* frame, std::vector<uint8_t>& classes) {
}
void ArkWebUsbDelegate::SetGuardPolicy(int32_t nweb_id, int32_t hardware_type, int32_t policy,
                                       const std::string& origin, bool is_incognito) {
  base::AutoLock lock(GetGuardPolicyLock());
  if (origin.empty()) {
    if (policy == kGuardPolicyDefault) {
      GlobalGuardPolicies().erase({nweb_id, hardware_type, is_incognito});
    } else {
      GlobalGuardPolicies()[{nweb_id, hardware_type, is_incognito}] = policy;
    }
  } else {
    PerOriginGuardPolicies()[std::make_tuple(nweb_id, origin, hardware_type, is_incognito)] = policy;
  }
}
int32_t ArkWebUsbDelegate::GetGuardPolicy(int32_t nweb_id, int32_t hardware_type, const std::string& origin,
                                          bool is_incognito) {
  base::AutoLock lock(GetGuardPolicyLock());
  auto it = PerOriginGuardPolicies().find( std::make_tuple(nweb_id, origin, hardware_type, is_incognito));
  if (it != PerOriginGuardPolicies().end()) {
    return it->second;
  }
  auto git = GlobalGuardPolicies().find({nweb_id, hardware_type, is_incognito});
  if (git != GlobalGuardPolicies().end()) {
    return git->second;
  }
  return static_cast<int32_t>(OHOS::NWeb::NWebDeviceGuardPolicy::ASK);
}
void ArkWebUsbDelegate::ClearGuardPoliciesForNWeb(int32_t nweb_id) {
  base::AutoLock lock(GetGuardPolicyLock());
  for (auto it = GlobalGuardPolicies().begin();
       it != GlobalGuardPolicies().end();) {
    if (std::get<0>(it->first) == nweb_id) {
      it = GlobalGuardPolicies().erase(it);
    } else {
      ++it;
    }
  }
  for (auto it = PerOriginGuardPolicies().begin();
       it != PerOriginGuardPolicies().end();) {
    if (std::get<0>(it->first) == nweb_id) {
      it = PerOriginGuardPolicies().erase(it);
    } else {
      ++it;
    }
  }
}
std::vector<OHOS::NWeb::NWebDevicePermissionDeviceIdentifier> ArkWebUsbDelegate::BuildFilteredDeviceList(
    const blink::mojom::WebUsbRequestDeviceOptionsPtr& options) {
  std::vector<OHOS::NWeb::NWebDevicePermissionDeviceIdentifier> device_infos;
  for (const auto& [guid, info] : device_map_) {
    if (device_infos.size() >= kMaxDeviceListSize) {
      break;
    }
    if (!options->filters.empty() && !device::UsbDeviceFilterMatchesAny(options->filters, *info)) {
      continue;
    }
    if (!options->exclusion_filters.empty() && device::UsbDeviceFilterMatchesAny(options->exclusion_filters, *info)) {
      continue;
    }
    std::u16string product_name = info->product_name.value_or(u"Unknown");
    if (product_name.empty()) {
      product_name = u"Unknown";
    }
    OHOS::NWeb::NWebDevicePermissionDeviceIdentifier di;
    di.vendor_id = static_cast<int32_t>(info->vendor_id);
    di.product_id = static_cast<int32_t>(info->product_id);
    di.device_key = guid;
    di.device_name = base::UTF16ToUTF8(product_name);
    device_infos.push_back(std::move(di));
  }
  return device_infos;
}
bool ArkWebUsbDelegate::PrepareChooserContext( content::RenderFrameHost& frame, ChooserContext& context,
    blink::mojom::WebUsbService::GetPermissionCallback& callback) {
  auto browser = CefBrowserHostBase::GetBrowserForHost(&frame);
  auto arkweb_browser = browser ? browser->AsArkWebBrowser() : nullptr;
  if (!arkweb_browser) {
    std::move(callback).Run(nullptr);
    return false;
  }
  context.nweb_id = arkweb_browser->GetNWebId();
  auto* outermost_main_frame = frame.GetOutermostMainFrameOrEmbedder();
  if (!outermost_main_frame) {
    std::move(callback).Run(nullptr);
    return false;
  }
  context.top_level_origin = outermost_main_frame->GetLastCommittedOrigin().GetURL().spec();
  context.request_id = std::to_string(context.nweb_id) + "_" + std::to_string(reinterpret_cast<uintptr_t>(
                           outermost_main_frame));
  context.is_incognito = outermost_main_frame->GetBrowserContext()->IsOffTheRecord();
  if (ResolveEffectiveGuardPolicy(context.nweb_id, kUsbHardwareType, context.top_level_origin, context.is_incognito) ==
      kGuardPolicyBlocked) {
    std::move(callback).Run(nullptr);
    return false;
  }
  return true;
}
std::unique_ptr<content::UsbChooser> ArkWebUsbDelegate::RunChooser( content::RenderFrameHost& frame,
    blink::mojom::WebUsbRequestDeviceOptionsPtr options, blink::mojom::WebUsbService::GetPermissionCallback callback) {
  if (delegate_ever_set_ && !initial_permissions_received_) {
    pending_chooser_requests_.push_back( {frame.GetGlobalId(), std::move(options), std::move(callback)});
    return std::make_unique<ArkWebUsbChooser>();
  }
  ChooserContext context;
  if (!PrepareChooserContext(frame, context, callback)) {
    return nullptr;
  }
  auto handler_delegate = ::GetDevicePermissionHandlerDelegateForNWeb(context.nweb_id);
  if (!handler_delegate) {
    std::move(callback).Run(nullptr);
    return nullptr;
  }
  RefreshDeviceMap();
  auto device_infos = BuildFilteredDeviceList(options);
  OHOS::NWeb::NWebDevicePermissionRequestBase request_info;
  request_info.hardware_type = OHOS::NWeb::NWebDevicePermissionHardwareType::USB;
  request_info.origin = context.top_level_origin;
  request_info.is_incognito = context.is_incognito;
  auto prev_it = active_picker_wrappers_.find(context.nweb_id);
  if (prev_it != active_picker_wrappers_.end() && prev_it->second) {
    handler_delegate->Cancel(prev_it->second);
    active_picker_wrappers_.erase(prev_it);
  }
  auto* wrapper = handler_delegate->OnDevicePicker( context.nweb_id, context.request_id, request_info, device_infos);
  if (!wrapper) {
    std::move(callback).Run(nullptr);
    return nullptr;
  }
  RegisterActivePicker(context.nweb_id, context.request_id);
  active_picker_wrappers_[context.nweb_id] = wrapper;
  picker_request_origins_[context.nweb_id] = context.top_level_origin;
  wrapper->nweb_id = context.nweb_id;
  wrapper->granted_callback = &OnDeviceGranted;
  wrapper->granted_callback_context = this;
  wrapper->mojo_callback = new blink::mojom::WebUsbService::GetPermissionCallback(std::move(callback));
  wrapper->mojo_callback_deleter = &DeleteMojoCallback;
  ResolvePendingPickerAnswer(wrapper);
  return std::make_unique<ArkWebUsbChooser>();
}
void ArkWebUsbDelegate::ResolvePendingPickerAnswer( ::NWebDevicePermissionRequestCallbackWrapper* wrapper) {
  if (!wrapper->pending_answer) {
    return;
  }
  auto* cb = static_cast<blink::mojom::WebUsbService::GetPermissionCallback*>( wrapper->mojo_callback);
  std::move(*cb).Run(std::move(wrapper->pending_device));
  wrapper->mojo_callback_deleter(wrapper->mojo_callback);
  wrapper->mojo_callback = nullptr;
  wrapper->mojo_callback_deleter = nullptr;
  wrapper->pending_answer = false;
  // The wrapper is intentionally leaked: Select/Cancel tasks posted from
  // application threads may still reference it.
}
bool ArkWebUsbDelegate::PageMayUseUsb(content::Page& page) {
  return true;
}
bool ArkWebUsbDelegate::CanRequestDevicePermission( content::BrowserContext* browser_context,
    const url::Origin& origin) {
  return true;
}
void ArkWebUsbDelegate::RevokeDevicePermissionWebInitiated( content::BrowserContext* browser_context,
    const url::Origin& origin, const device::mojom::UsbDeviceInfo& device) {
  std::string guid = device.guid;
  NotifyPermissionRevoked(guid, origin, static_cast<int32_t>(device.vendor_id),
                          static_cast<int32_t>(device.product_id));
  for (auto& observer : observers_) {
    observer.OnDeviceRemoved(device);
  }
  RevokePermission(guid);
}
void ArkWebUsbDelegate::NotifyPermissionRevoked(const std::string& guid, const url::Origin& origin, int32_t vendor_id,
                                                 int32_t product_id) {
  int32_t nweb_id = GetNWebIdForGuid(guid);
  if (nweb_id < 0) {
    LOG(WARNING) << "ArkWebUsbDelegate::NotifyPermissionRevoked no nweb_id " "for guid=" << guid;
    return;
  }
  auto* handler = ::GetDevicePermissionHandlerDelegateForNWeb(nweb_id);
  if (!handler) {
    LOG(ERROR) << "ArkWebUsbDelegate::NotifyPermissionRevoked no handler " "for nweb_id=" << nweb_id;
    return;
  }
  OHOS::NWeb::NWebDevicePermissionHandlerDelegate::PermissionRevokedParams params;
  params.nweb_id = nweb_id;
  params.origin = origin.GetURL().spec();
  params.device_guid = guid;
  params.vendor_id = vendor_id;
  params.product_id = product_id;
  handler->NotifyPermissionRevoked(params);
}
const device::mojom::UsbDeviceInfo* ArkWebUsbDelegate::GetDeviceInfo( content::BrowserContext* browser_context,
    const std::string& guid) {
  auto it = device_map_.find(guid);
  if (it != device_map_.end()) {
    return it->second.get();
  }
  return nullptr;
}
bool ArkWebUsbDelegate::HasDevicePermission( content::BrowserContext* browser_context, content::RenderFrameHost* frame,
    const url::Origin& origin, const device::mojom::UsbDeviceInfo& device_info) {
  std::string origin_spec = origin.GetURL().spec();
  int32_t nweb_id = -1;
  if (frame) {
    auto browser = CefBrowserHostBase::GetBrowserForHost(frame);
    auto arkweb_browser = browser ? browser->AsArkWebBrowser() : nullptr;
    if (arkweb_browser) {
      nweb_id = arkweb_browser->GetNWebId();
    }
  }
  bool is_incognito = browser_context && browser_context->IsOffTheRecord();
  if (ResolveEffectiveGuardPolicy(nweb_id, kUsbHardwareType, origin_spec, is_incognito) == kGuardPolicyBlocked) {
    return false;
  }
  if (nweb_id >= 0) {
    auto state_it = nweb_permissions_.find(nweb_id);
    if (state_it == nweb_permissions_.end()) {
      return false;
    }
    const NWebPermissionState& state = state_it->second;
    auto origins_it = state.guid_origins.find(device_info.guid);
    if (origins_it != state.guid_origins.end()) {
      return origins_it->second.count(origin_spec) > 0;
    }
    return state.granted_guids.count(device_info.guid) > 0;
  }
  bool has_origin_data = false;
  for (const auto& [state_nweb_id, state] : nweb_permissions_) {
    auto origins_it = state.guid_origins.find(device_info.guid);
    if (origins_it != state.guid_origins.end()) {
      has_origin_data = true;
      if (origins_it->second.count(origin_spec) > 0) {
        return true;
      }
    }
  }
  if (has_origin_data) {
    return false;
  }
  return IsGrantedByAnyNWeb(device_info.guid);
}
void ArkWebUsbDelegate::GetDevices( content::BrowserContext* browser_context,
    blink::mojom::WebUsbService::GetDevicesCallback callback) {
  if (!delegate_ever_set_) {
    std::move(callback).Run({});
    return;
  }
  if (!initial_permissions_received_) {
    pending_get_devices_callbacks_.push_back(std::move(callback));
    return;
  }
  RefreshDeviceMap();
  std::set<std::string> granted_guids;
  for (const auto& [nweb_id, state] : nweb_permissions_) {
    granted_guids.insert(state.granted_guids.begin(), state.granted_guids.end());
  }
  std::vector<device::mojom::UsbDeviceInfoPtr> result;
  for (const auto& guid : granted_guids) {
    auto it = device_map_.find(guid);
    if (it != device_map_.end()) {
      result.push_back(it->second.Clone());
    } else {
      LOG(WARNING) << "ArkWebUsbDelegate::GetDevices granted device not in " "map, skipping: guid=" << guid;
    }
  }
  std::move(callback).Run(std::move(result));
}
void ArkWebUsbDelegate::GetDevice( content::BrowserContext* browser_context, const std::string& guid,
    base::span<const uint8_t> blocked_interface_classes,
    mojo::PendingReceiver<device::mojom::UsbDevice> device_receiver,
    mojo::PendingRemote<device::mojom::UsbDeviceClient> device_client) {
  auto ohos_it = ohos_device_map_.find(guid);
  if (ohos_it == ohos_device_map_.end()) {
    LOG(WARNING) << "ArkWebUsbDelegate::GetDevice device not in " "ohos_device_map_, dropping";
    return;
  }
  const OhosUsbDevice& ohos_device = ohos_it->second;
  int32_t nweb_id = GetNWebIdForGuid(guid);
  if (nweb_id < 0) {
    LOG(WARNING) << "ArkWebUsbDelegate::GetDevice no nweb_id for guid=" << guid;
    return;
  }
  ArkWebUsbDeviceImpl::Create(ohos_device, nweb_id, this, std::move(device_receiver), std::move(device_client));
}
void ArkWebUsbDelegate::AddObserver(content::BrowserContext* browser_context, Observer* observer) {
  observers_.AddObserver(observer);
}
void ArkWebUsbDelegate::RemoveObserver( content::BrowserContext* browser_context, Observer* observer) {
  observers_.RemoveObserver(observer);
}
bool ArkWebUsbDelegate::IsServiceWorkerAllowedForOrigin( const url::Origin& origin) {
  return false;
}
void ArkWebUsbDelegate::IncrementConnectionCount( content::BrowserContext* browser_context, const url::Origin& origin)
{
}
void ArkWebUsbDelegate::DecrementConnectionCount( content::BrowserContext* browser_context, const url::Origin& origin)
{
}
}  // namespace arkweb
