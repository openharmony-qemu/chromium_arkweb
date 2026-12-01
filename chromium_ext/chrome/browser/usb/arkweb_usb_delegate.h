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

#ifndef ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_USB_ARKWEB_USB_DELEGATE_H_
#define ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_USB_ARKWEB_USB_DELEGATE_H_

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/values.h"
#include "base/observer_list.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/usb_chooser.h"
#include "content/public/browser/usb_delegate.h"
#include "third_party/blink/public/mojom/usb/web_usb_service.mojom.h"
#include "services/device/public/mojom/usb_device.mojom.h"
#include "ohos_nweb/include/nweb_device_permission_delegate.h"
#include "arkweb/ohos_adapter_ndk/arkts_adapter/arkts_usb_adapter.h"
#include "nweb_device_permission_handler_delegate.h"

namespace arkweb {

class ArkWebUsbDeviceImpl;

// ArkWeb implementation of content::UsbDelegate. Bridges Chromium's WebUSB
// chooser flow to the application's onDeviceSelect callback.
class ArkWebUsbDelegate : public content::UsbDelegate {
 public:
  ArkWebUsbDelegate();
  ArkWebUsbDelegate(const ArkWebUsbDelegate&) = delete;
  ArkWebUsbDelegate& operator=(const ArkWebUsbDelegate&) = delete;
  ~ArkWebUsbDelegate() override;

  // Records a picker Select(): grants the device and attributes it to the
  // requesting origin.
  void GrantDevice(const std::string& guid, int32_t nweb_id);

  bool IsDeviceGranted(const std::string& guid) const;

  // Returns the singleton, or nullptr if not created yet.
  static ArkWebUsbDelegate* GetInstance();

  // Revokes the given device (or all devices when guid is empty).
  void RevokePermission(const std::string& guid);

  // Revokes the origin from every device; devices left with no origin are
  // revoked entirely.
  void RevokePermissionsForOrigin(const std::string& origin);

  // Revokes |origin|'s grant of one device; the device itself is revoked only
  // when no other origin is still granted.
  void RevokePermissionForOrigin(const std::string& guid,
                                 const std::string& origin);

  // Guard policy accessors. Static because the store must work before the
  // lazily-created singleton exists. Policies are scoped per NWeb: each web
  // component owns its own configuration, and one component's handshake reply
  // must not clobber another's. Per-origin policies are stored as-is,
  // including DEFAULT ("follow global"); GetGuardPolicy returns stored values,
  // and enforcement resolves DEFAULT via the global policy, then ASK.
  static void SetGuardPolicy(int32_t nweb_id, int32_t hardware_type,
                             int32_t policy, const std::string& origin,
                             bool is_incognito);
  static int32_t GetGuardPolicy(int32_t nweb_id, int32_t hardware_type,
                                const std::string& origin, bool is_incognito);
  // Clears one NWeb's entries (its reply is a complete snapshot).
  static void ClearGuardPoliciesForNWeb(int32_t nweb_id);

  // Post-setDelegate handshake querying the app's full permission state.
  void NotifyInitialDevicePermissions(int32_t nweb_id);
  // Defers the handshake until the singleton exists. UI thread only.
  static void NotifyInitialDevicePermissionsOrDefer(int32_t nweb_id);

  // Active picker tracking: onDeviceListUpdated is delivered only while open.
  void RegisterActivePicker(int32_t nweb_id, const std::string& request_id);
  void UnregisterActivePicker(int32_t nweb_id);
  // Unregisters only when |request_id| is still the active request, so a
  // late Cancel of a replaced picker cannot clear the newer one.
  void UnregisterActivePicker(int32_t nweb_id, const std::string& request_id);

  // USB attach/detach handlers (UI thread).
  void OnUsbDeviceAdded(const OhosUsbDevice& device);
  void OnUsbDeviceRemoved(const OhosUsbDevice& device);

  // content::UsbDelegate
  void AdjustProtectedInterfaceClasses(content::BrowserContext* browser_context,
                                       const url::Origin& origin,
                                       content::RenderFrameHost* frame,
                                       std::vector<uint8_t>& classes) override;
  std::unique_ptr<content::UsbChooser> RunChooser(
      content::RenderFrameHost& frame,
      blink::mojom::WebUsbRequestDeviceOptionsPtr options,
      blink::mojom::WebUsbService::GetPermissionCallback callback) override;
  bool PageMayUseUsb(content::Page& page) override;
  bool CanRequestDevicePermission(content::BrowserContext* browser_context,
                                  const url::Origin& origin) override;
  void RevokeDevicePermissionWebInitiated(
      content::BrowserContext* browser_context,
      const url::Origin& origin,
      const device::mojom::UsbDeviceInfo& device) override;
  const device::mojom::UsbDeviceInfo* GetDeviceInfo(
      content::BrowserContext* browser_context,
      const std::string& guid) override;
  bool HasDevicePermission(
      content::BrowserContext* browser_context,
      content::RenderFrameHost* frame,
      const url::Origin& origin,
      const device::mojom::UsbDeviceInfo& device_info) override;
  void GetDevices(
      content::BrowserContext* browser_context,
      blink::mojom::WebUsbService::GetDevicesCallback callback) override;
  void GetDevice(
      content::BrowserContext* browser_context,
      const std::string& guid,
      base::span<const uint8_t> blocked_interface_classes,
      mojo::PendingReceiver<device::mojom::UsbDevice> device_receiver,
      mojo::PendingRemote<device::mojom::UsbDeviceClient> device_client)
      override;
  void AddObserver(content::BrowserContext* browser_context,
                   Observer* observer) override;
  void RemoveObserver(content::BrowserContext* browser_context,
                      Observer* observer) override;
  bool IsServiceWorkerAllowedForOrigin(const url::Origin& origin) override;
  void IncrementConnectionCount(content::BrowserContext* browser_context,
                                const url::Origin& origin) override;
  void DecrementConnectionCount(content::BrowserContext* browser_context,
                                const url::Origin& origin) override;

 private:
  // Delivers onDeviceListUpdated while a picker is active.
  void NotifyDeviceListUpdated(
      int32_t nweb_id,
      OHOS::NWeb::NWebDeviceListUpdateAction action,
      const device::mojom::UsbDeviceInfo& device_info);

  // Refreshes device_map_/ohos_device_map_ from ArktsUsbAdapter.
  void RefreshDeviceMap();

  // Notifies the app that a permission was revoked (JS forget()).
  void NotifyPermissionRevoked(const std::string& guid,
                               const url::Origin& origin,
                               int32_t vendor_id,
                               int32_t product_id);

  // Parses the "guard" section of a reply entry into the policy store.
  void ParseGuardPoliciesFromEntry(int32_t nweb_id,
                                   const base::Value::Dict& entry_dict,
                                   int32_t hw_type);

  // Parses one permission item into |nweb_id|'s permission state.
  void ParsePermissionItem(int32_t nweb_id, const base::Value::Dict& perm);

  // Drops device-permission bookkeeping before rebuilding state from a fresh
  // config reply. Guard policies are cleared only for |nweb_id|.
  void ResetDevicePermissionState(int32_t nweb_id);

  // Maps a stale guid to an attached device with the same vid:pid when the
  // device has no serial number.
  std::string ResolveStaleGuid(const std::string& guid,
                               int32_t vendor_id, int32_t product_id);

  // Migrates state when a reconnected device gets a new guid.
  void MigrateGrantedDeviceGuid(const std::string& old_guid,
                                const std::string& new_guid);

  // Builds the picker list from device_map_ applying W3C filters.
  std::vector<OHOS::NWeb::NWebDevicePermissionDeviceIdentifier>
  BuildFilteredDeviceList(
      const blink::mojom::WebUsbRequestDeviceOptionsPtr& options);

  struct ChooserContext {
    int32_t nweb_id = -1;
    std::string request_id;
    std::string top_level_origin;
    bool is_incognito = false;
  };

  // Fills |context| and enforces the guard policy; on failure resolves
  // |callback| with nullptr and returns false.
  bool PrepareChooserContext(
      content::RenderFrameHost& frame,
      ChooserContext& context,
      blink::mojom::WebUsbService::GetPermissionCallback& callback);

  // Flushes GetDevices callbacks deferred until the initial handshake.
  void FlushPendingGetDevicesCallbacks();

  // Flushes requestDevice() chooser requests deferred until the initial
  // handshake, so the guard policy store is populated before enforcement.
  void FlushPendingChooserRequests();

  // Resolves an answer that arrived before RunChooser finished setup.
  void ResolvePendingPickerAnswer(
      ::NWebDevicePermissionRequestCallbackWrapper* wrapper);

  // Handles the app's reply to the initial handshake.
  void OnInitialPermissionsReply(
      int32_t nweb_id,
      const std::string& config);

  std::map<std::string, device::mojom::UsbDeviceInfoPtr> device_map_;
  // Raw descriptors, needed for ArktsUsbAdapter calls in GetDevice().
  std::map<std::string, OhosUsbDevice> ohos_device_map_;

  // Per-NWeb device permission state. Each web component owns its own
  // snapshot (from its handshake reply or picker grants), so one component's
  // reply cannot clear another's grants.
  struct NWebPermissionState {
    // Devices granted in this NWeb; getDevices() returns their union.
    std::set<std::string> granted_guids;
    // Device guid -> origins allowed by the application in this NWeb.
    std::map<std::string, std::set<std::string>> guid_origins;
    // Stable identity (vid:pid:serial) -> current guid, for reconnection.
    std::map<std::string, std::string> device_id_to_guid;
  };
  std::map<int32_t, NWebPermissionState> nweb_permissions_;

  // Returns the NWeb that owns |guid|, or -1 when no NWeb has it.
  int32_t GetNWebIdForGuid(const std::string& guid) const;
  // Returns the guid recorded for |device_id| in any NWeb, or empty.
  std::string FindGuidForDeviceId(const std::string& device_id) const;
  // True when any NWeb has |guid| granted.
  bool IsGrantedByAnyNWeb(const std::string& guid) const;
  // True when any NWeb still records an origin grant for |guid|.
  bool HasAnyOriginGrant(const std::string& guid) const;

  // NWeb id -> origin of its latest picker request (picker grant attribution).
  std::map<int32_t, std::string> picker_request_origins_;
  // NWeb id -> request_id of the active picker.
  std::map<int32_t, std::string> active_picker_request_ids_;
  // NWeb id -> wrapper of the active picker, so a new request can end the
  // previous one as cancel (one picker per page, all hardware types).
  std::map<int32_t, ::NWebDevicePermissionRequestCallbackWrapper*>
      active_picker_wrappers_;

  base::ObserverList<Observer> observers_;

  // True once the initial handshake reply has been processed.
  bool initial_permissions_received_ = false;
  // True once any NWeb registered a delegate.
  bool delegate_ever_set_ = false;
  std::vector<blink::mojom::WebUsbService::GetDevicesCallback>
      pending_get_devices_callbacks_;

  // requestDevice() requests deferred until the initial handshake populates
  // the guard policy store. The frame is re-resolved by id at flush time.
  struct PendingChooserRequest {
    content::GlobalRenderFrameHostId frame_id;
    blink::mojom::WebUsbRequestDeviceOptionsPtr options;
    blink::mojom::WebUsbService::GetPermissionCallback callback;
  };
  std::vector<PendingChooserRequest> pending_chooser_requests_;

  // Guard policy storage is process-wide static (see Set/GetGuardPolicy).

  static ArkWebUsbDelegate* instance_;
};

}  // namespace arkweb

#endif  // ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_USB_ARKWEB_USB_DELEGATE_H_
