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

#include "content/browser/renderer_host/render_frame_host_impl.h"
#include "content/common/frame.mojom.h"
#include "content/common/frame_messages.mojom.h"
#include "content/common/frame_messages.mojom-forward.h"
#include "content/public/test/test_browser_context.h"
#include "content/public/common/content_client.h"
#include "content/public/browser/disallow_activation_reason.h"
#include "content/browser/loader/file_url_loader_factory.h"
#include "content/public/common/alternative_error_page_override_info.mojom.h"
#include "third_party/blink/public/common/navigation/navigation_params.h"
#include "components/download/public/common/download_url_parameters.h"
#include "content/common/navigation_client.mojom.h"
#include "net/base/net_errors.h"
#include "net/dns/public/resolve_error_info.h"
#include "net/traffic_annotation/network_traffic_annotation_test_helper.h"
#include "third_party/blink/public/mojom/devtools/console_message.mojom.h"
#include "third_party/blink/public/mojom/frame/frame.mojom.h"
#include <fcntl.h>

extern "C" __attribute__((weak)) int __llvm_profile_write_file(void);

namespace content {

extern void CommitNavigationExt(const std::string& effective_scheme,
    ContentBrowserClient::NonNetworkURLLoaderFactoryMap& non_network_factories,
    BrowserContext* browser_context);

class RenderFrameHostImplForIncludeTest : public RenderFrameHostImplTest {
public:
  void SetFrame(mojo::AssociatedRemote<mojom::Frame>& frame, RenderFrameHostImpl* rfh) {
    rfh->frame_ = std::move(frame);
  }

  RenderFrameHostImpl::PageCloseState GetPageCloseState(RenderFrameHostImpl* rfh) {
    return rfh->page_close_state_;
  }

  void SetDelegate(RenderFrameHostImpl* rfh, RenderFrameHostDelegate* delegate) {
    rfh->delegate_ = delegate;
  }

  void TestOnPdfLoadEvent(RenderFrameHostImpl* rfh, int32_t result, const std::string& url) {
    rfh->OnPdfLoadEvent(result, url);
  }

  void TestOnPdfScrollAtBottom(RenderFrameHostImpl* rfh, const std::string& url) {
    rfh->OnPdfScrollAtBottom(url);
  }

  const RenderFrameHostImpl::PageCloseState expect_page_close_state =
      RenderFrameHostImpl::PageCloseState::kNotClosing;

  net::Error TestGetNetErrorCode(RenderFrameHostImpl* rfh) {
    return rfh->GetNetErrorCode();
  }
};

TEST_F(RenderFrameHostImplForIncludeTest, SendAccessibilityEvent_BasicCall) {
  int64_t accessibilityId = 123;
  int32_t eventType = 1;
  std::string argument = "test argument";

  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->SendAccessibilityEvent(accessibilityId, eventType, argument));
}

TEST_F(RenderFrameHostImplForIncludeTest, GetCreateNewWindow_NoDelegate) {
  GURL target_url = GURL("https://parent.example.test/");
  WindowOpenDisposition disposition = WindowOpenDisposition::NEW_POPUP;
  bool allow_popup = true;
  auto features = blink::mojom::WindowFeatures::New();
  content::mojom::FrameHost::GetCreateNewWindowCallback callback = base::DoNothing();
  
  RenderFrameHostImpl* rfh = main_test_rfh();
  auto delegate = rfh->delegate();
  SetDelegate(rfh, nullptr);
  ASSERT_FALSE(rfh->delegate());
  rfh->GetCreateNewWindow(target_url, disposition, allow_popup,
                          std::move(features), std::move(callback));
  SetDelegate(rfh, delegate);
  ASSERT_TRUE(rfh->delegate());
}

TEST_F(RenderFrameHostImplForIncludeTest, GetCreateNewWindow_AllowPopupTrue) {
  GURL target_url = GURL("https://parent.example.test/");
  WindowOpenDisposition disposition = WindowOpenDisposition::NEW_POPUP;
  bool allow_popup = true;
  auto features = blink::mojom::WindowFeatures::New();
  content::mojom::FrameHost::GetCreateNewWindowCallback callback = base::DoNothing();
  
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(
      rfh->GetCreateNewWindow(target_url, disposition, allow_popup,
                              std::move(features), std::move(callback)));
}

TEST_F(RenderFrameHostImplForIncludeTest, GetCreateNewWindow_AllowPopupFalse_HasTransientActivation) {
  GURL target_url = GURL("https://parent.example.test/");
  WindowOpenDisposition disposition = WindowOpenDisposition::NEW_POPUP;
  bool allow_popup = false;
  auto features = blink::mojom::WindowFeatures::New();
  content::mojom::FrameHost::GetCreateNewWindowCallback callback = base::DoNothing();
  
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(
      rfh->GetCreateNewWindow(target_url, disposition, allow_popup,
                              std::move(features), std::move(callback)));
}

TEST_F(RenderFrameHostImplForIncludeTest, GetCreateNewWindow_AllowPopupFalse_NoTransientActivation) {
  GURL target_url = GURL("https://parent.example.test/");
  WindowOpenDisposition disposition = WindowOpenDisposition::NEW_POPUP;
  bool allow_popup = false;
  auto features = blink::mojom::WindowFeatures::New();
  content::mojom::FrameHost::GetCreateNewWindowCallback callback = base::DoNothing();

  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(
      rfh->GetCreateNewWindow(target_url, disposition, allow_popup,
                              std::move(features), std::move(callback)));
}

TEST_F(RenderFrameHostImplForIncludeTest, GenerateCodeCache_OptionsConversion) {
  const std::string test_url = "https://example.com/script.js";
  const std::string test_script = "console.log('Hello World');";

  std::map<std::string, std::string> response_headers = {
      {"Content-Type", "application/javascript"},
      {"Cache-Control", "max-age=3600"}
  };
  auto cache_options = std::make_shared<oh_code_cache::CacheOptions>(response_headers);

  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->GenerateCodeCache(test_url, test_script, cache_options, base::DoNothing()));
}

TEST_F(RenderFrameHostImplForIncludeTest, GenerateCodeCache_NoResponseHeaders) {
  const std::string test_url = "https://example.com/script.js";
  const std::string test_script = "console.log('Hello World');";

  std::map<std::string, std::string> empty_headers;
  auto cache_options = std::make_shared<oh_code_cache::CacheOptions>(empty_headers);

  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->GenerateCodeCache(test_url, test_script, cache_options, base::DoNothing()));
}

TEST_F(RenderFrameHostImplForIncludeTest, OnClearContextMenu_ReadyToBeDeleted) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  rfh->SetLifecycleState(RenderFrameHostImpl::LifecycleStateImpl::kReadyToBeDeleted);
  EXPECT_TRUE(rfh->IsInactiveAndDisallowActivation(DisallowActivationReasonId::kShowContextMenu));
  rfh->OnClearContextMenu();
}

TEST_F(RenderFrameHostImplForIncludeTest, OnClearContextMenu_Active) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  rfh->SetLifecycleState(RenderFrameHostImpl::LifecycleStateImpl::kActive);
  EXPECT_FALSE(rfh->IsInactiveAndDisallowActivation(DisallowActivationReasonId::kShowContextMenu));
  rfh->OnClearContextMenu();
}

TEST_F(RenderFrameHostImplForIncludeTest, UpdateAdBlockEnabledToRender_SiteAdblockEnableTrue) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  bool site_adblock_enabled = true;
  ASSERT_NO_FATAL_FAILURE(rfh->UpdateAdBlockEnabledToRender(site_adblock_enabled));
}

TEST_F(RenderFrameHostImplForIncludeTest, UpdateAdBlockEnabledToRender_SiteAdblockEnableFalse) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  bool site_adblock_enabled = false;
  ASSERT_NO_FATAL_FAILURE(rfh->UpdateAdBlockEnabledToRender(site_adblock_enabled));
}

// A child (non-main) frame exercises the early-return branch of
// UpdateAdBlockEnabledToRender before it touches the speculative/current frame
// hosts, covering the (IsMainFrame() == false) true branch that the main-frame
// cases above cannot reach.
TEST_F(RenderFrameHostImplForIncludeTest, UpdateAdBlockEnabledToRender_SubFrame) {
  auto* child_frame = main_test_rfh()->AppendChild("child");
  bool site_adblock_enabled = true;
  ASSERT_NO_FATAL_FAILURE(
      child_frame->UpdateAdBlockEnabledToRender(site_adblock_enabled));
}

TEST_F(RenderFrameHostImplForIncludeTest, MouseSelectMenuShow_WithDelegate) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->MouseSelectMenuShow(true));
  ASSERT_NO_FATAL_FAILURE(rfh->MouseSelectMenuShow(false));
}

TEST_F(RenderFrameHostImplForIncludeTest, MouseSelectMenuShow_NoDelegate) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  auto delegate = rfh->delegate();
  SetDelegate(rfh, nullptr);
  ASSERT_FALSE(rfh->delegate());
  rfh->MouseSelectMenuShow(true);
  SetDelegate(rfh, delegate);
  ASSERT_TRUE(rfh->delegate());
}

TEST_F(RenderFrameHostImplForIncludeTest, ChangeVisibilityOfQuickMenu_WithDelegate) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->ChangeVisibilityOfQuickMenu());
}

TEST_F(RenderFrameHostImplForIncludeTest, ChangeVisibilityOfQuickMenu_NoDelegate) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  auto delegate = rfh->delegate();
  SetDelegate(rfh, nullptr);
  ASSERT_FALSE(rfh->delegate());
  rfh->ChangeVisibilityOfQuickMenu();
  SetDelegate(rfh, delegate);
  ASSERT_TRUE(rfh->delegate());
}

TEST_F(RenderFrameHostImplForIncludeTest, CloseImageOverlaySelection_WithDelegate) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->CloseImageOverlaySelection());
}

TEST_F(RenderFrameHostImplForIncludeTest, CloseImageOverlaySelection_NoDelegate) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  auto delegate = rfh->delegate();
  SetDelegate(rfh, nullptr);
  ASSERT_FALSE(rfh->delegate());
  rfh->CloseImageOverlaySelection();
  SetDelegate(rfh, delegate);
  ASSERT_TRUE(rfh->delegate());
}

TEST_F(RenderFrameHostImplForIncludeTest, IsJsDialogShowOrBeforeUnloadTimedOut_NoDelegate) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  auto delegate = rfh->delegate();
  SetDelegate(rfh, nullptr);
  ASSERT_FALSE(rfh->delegate());
  EXPECT_FALSE(rfh->IsJsDialogShowOrBeforeUnloadTimedOut());
  SetDelegate(rfh, delegate);
  ASSERT_TRUE(rfh->delegate());
}

TEST_F(RenderFrameHostImplForIncludeTest, IsJsDialogShowOrBeforeUnloadTimedOut_WithDelegate) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  rfh->IsJsDialogShowOrBeforeUnloadTimedOut();
  EXPECT_TRUE(GetPageCloseState(rfh) == expect_page_close_state);
}

TEST_F(RenderFrameHostImplForIncludeTest, CommitNavigationExt_WithResourcesScheme) {
  const std::string effective_scheme = url::kResourcesScheme;
  ContentBrowserClient::NonNetworkURLLoaderFactoryMap non_network_factories;
  
  EXPECT_TRUE(non_network_factories.empty());
  std::unique_ptr<TestBrowserContext> browser_context = std::make_unique<TestBrowserContext>();
  CommitNavigationExt(effective_scheme, non_network_factories, browser_context.get());
  
  EXPECT_EQ(non_network_factories.size(), 1u);
  EXPECT_TRUE(non_network_factories.find(url::kResourcesScheme) != non_network_factories.end());
  EXPECT_TRUE(non_network_factories[url::kResourcesScheme].is_valid());
}

TEST_F(RenderFrameHostImplForIncludeTest, CommitNavigationExt_WithNonResourcesScheme) {
  const std::string effective_scheme = "http";
  ContentBrowserClient::NonNetworkURLLoaderFactoryMap non_network_factories;

  std::unique_ptr<TestBrowserContext> browser_context = std::make_unique<TestBrowserContext>();
  CommitNavigationExt(effective_scheme, non_network_factories, browser_context.get());

  EXPECT_TRUE(non_network_factories.empty());
}

TEST_F(RenderFrameHostImplForIncludeTest, GetWorldId_EmptyName) {
  const std::string empty_world_name = "";
  int32_t world_id = 0;
    
  RenderFrameHostImpl* rfh = main_test_rfh();
  bool result = rfh->GetWorldId(empty_world_name, &world_id);
  
  EXPECT_FALSE(result);
}

TEST_F(RenderFrameHostImplForIncludeTest, GetWorldId_NewName) {
  const std::string world_name = "test_world";
  int32_t world_id = 0;
  
  RenderFrameHostImpl* rfh = main_test_rfh();
  bool result = rfh->GetWorldId(world_name, &world_id);
  
  EXPECT_TRUE(result);
}

TEST_F(RenderFrameHostImplForIncludeTest, GetWorldId_ExistingName) {
  const std::string world_name = "test_world";
  int32_t first_world_id = 0;
  int32_t second_world_id = 0;

  RenderFrameHostImpl* rfh = main_test_rfh();
  rfh->GetWorldId(world_name, &first_world_id);
  bool result = rfh->GetWorldId(world_name, &second_world_id);
  
  EXPECT_TRUE(result);
  EXPECT_EQ(first_world_id, second_world_id);
}

TEST_F(RenderFrameHostImplForIncludeTest, GetWorldId_IncrementalNames) {
  const std::string world_name1 = "test_world_1";
  const std::string world_name2 = "test_world_2";
  const std::string world_name3 = "test_world_3";
  int32_t world_id1 = 0;
  int32_t world_id2 = 0;
  int32_t world_id3 = 0;

  RenderFrameHostImpl* rfh = main_test_rfh();
  rfh->GetWorldId(world_name1, &world_id1);
  
  rfh->GetWorldId(world_name2, &world_id2);
  
  rfh->GetWorldId(world_name3, &world_id3);
  
  EXPECT_EQ(world_id2, world_id1 + 1);
  EXPECT_EQ(world_id3, world_id2 + 1);
}

// Insert world names in reverse-alphabetical order so the std::map (key-sorted)
// max-value loop in GetWorldId sees a non-monotonic value, covering the
// (pair.second > maxValue) false branch.
TEST_F(RenderFrameHostImplForIncludeTest, GetWorldId_NonMonotonicOrder) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  int32_t id_z = 0;
  int32_t id_y = 0;
  int32_t id_x = 0;
  EXPECT_TRUE(rfh->GetWorldId("zzz", &id_z));
  EXPECT_TRUE(rfh->GetWorldId("yyy", &id_y));
  // Third insert runs the max-value loop; "zzz" sorts after "yyy" but holds a
  // smaller value -> the (pair.second > maxValue) false branch is taken.
  EXPECT_TRUE(rfh->GetWorldId("xxx", &id_x));
  EXPECT_EQ(id_z, 10001);
  EXPECT_EQ(id_y, 10002);
  EXPECT_EQ(id_x, 10003);  // max(10001, 10002) + 1
}

TEST_F(RenderFrameHostImplForIncludeTest, ExecuteJavaScriptInFrames_WithWorldName) {
  const std::string world_name = "test_world";
  int32_t world_id = 0;

  RenderFrameHostImpl* rfh = main_test_rfh();
  bool result = rfh->GetWorldId(world_name, &world_id);
  EXPECT_TRUE(result);

  std::u16string javascript = u"alert('Hello World');";
  bool recursive = true;
  std::string worldName = "test_world";
  RenderFrameHost::JavaScriptResultCallback callback = base::DoNothing();

  rfh->ExecuteJavaScriptInFrames(javascript, recursive, worldName, std::move(callback));
}

TEST_F(RenderFrameHostImplForIncludeTest, ExecuteJavaScriptInFrames_WithoutWorldName) {
  std::u16string javascript = u"alert('Hello World');";
  bool recursive = true;
  std::string empty_world_name = "";
  RenderFrameHost::JavaScriptResultCallback callback = base::DoNothing();

  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(
      rfh->ExecuteJavaScriptInFrames(javascript, recursive, empty_world_name, std::move(callback)));
}

TEST_F(RenderFrameHostImplForIncludeTest, ExecuteJavaScriptInFrames_NonRecursive) {
  std::u16string javascript = u"alert('Hello World');";
  bool recursive = false;
  std::string empty_world_name = "";
  RenderFrameHost::JavaScriptResultCallback callback = base::DoNothing();

  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(
      rfh->ExecuteJavaScriptInFrames(javascript, recursive, empty_world_name, std::move(callback)));
}

TEST_F(RenderFrameHostImplForIncludeTest, OnPdfScrollAtBottom_WithDelegate) {
  std::string url = "https://example.com/document.pdf";
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_TRUE(rfh->delegate());
  TestOnPdfScrollAtBottom(rfh, url);
}

TEST_F(RenderFrameHostImplForIncludeTest, OnPdfScrollAtBottom_NoDelegate) {
  std::string url = "https://example.com/document.pdf";
  RenderFrameHostImpl* rfh = main_test_rfh();
  auto delegate = rfh->delegate();
  SetDelegate(rfh, nullptr);
  ASSERT_FALSE(rfh->delegate());
  TestOnPdfScrollAtBottom(rfh, url);
  SetDelegate(rfh, delegate);
  ASSERT_TRUE(rfh->delegate());
}

TEST_F(RenderFrameHostImplForIncludeTest, OnPdfLoadEvent_WithDelegate) {
  std::string url = "https://example.com/document.pdf";
  int32_t result = 0;
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_TRUE(rfh->delegate());
  TestOnPdfLoadEvent(rfh, result, url);
}

TEST_F(RenderFrameHostImplForIncludeTest, OnPdfLoadEvent_NoDelegate) {
  std::string url = "https://example.com/document.pdf";
  int32_t result = 0;
  RenderFrameHostImpl* rfh = main_test_rfh();
  auto delegate = rfh->delegate();
  SetDelegate(rfh, nullptr);
  ASSERT_FALSE(rfh->delegate());
  TestOnPdfLoadEvent(rfh, result, url);
  SetDelegate(rfh, delegate);
  ASSERT_TRUE(rfh->delegate());
}

TEST_F(RenderFrameHostImplForIncludeTest, OnDocumentEndReady) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->OnDocumentEndReady());
}

// The main frame has no parent, so the existing case only covers the
// (GetParent() == nullptr) false branch. A child frame has a non-null parent,
// covering the true branch that populates frameInfo.parentId from the parent's
// global id.
TEST_F(RenderFrameHostImplForIncludeTest, OnDocumentEndReady_WithParent) {
  auto* child_frame = main_test_rfh()->AppendChild("child");
  ASSERT_NO_FATAL_FAILURE(child_frame->OnDocumentEndReady());
}

#if BUILDFLAG(ARKWEB_FLING)
TEST_F(RenderFrameHostImplForIncludeTest, OnNestedScroll_BasicCall) {
  float delta_x = 10.0f;
  float delta_y = 10.0f;

  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->OnNestedScroll(delta_x, delta_y));
}

TEST_F(RenderFrameHostImplForIncludeTest, OnNestedFling_BasicCall) {
  float velocity_x = 10.0f;
  float velocity_y = 10.0f;

  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->OnNestedFling(velocity_x, velocity_y));
}
#endif  // BUILDFLAG(ARKWEB_FLING)

#if BUILDFLAG(ARKWEB_MENU)
TEST_F(RenderFrameHostImplForIncludeTest, HideQuickMenu_WithDelegateNotShowing) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->HideQuickMenu());
}

TEST_F(RenderFrameHostImplForIncludeTest, HideQuickMenu_NoDelegate) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  auto delegate = rfh->delegate();
  SetDelegate(rfh, nullptr);
  ASSERT_FALSE(rfh->delegate());
  rfh->HideQuickMenu();
  SetDelegate(rfh, delegate);
  ASSERT_TRUE(rfh->delegate());
}
#endif  // BUILDFLAG(ARKWEB_MENU)

TEST_F(RenderFrameHostImplForIncludeTest, GetAllImage_WithFrame) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->GetAllImage(1, "https://example.com/img.png", base::DoNothing()));
}

TEST_F(RenderFrameHostImplForIncludeTest, GetAllImage_NoFrame) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  mojo::AssociatedRemote<mojom::Frame> unbound_frame;
  SetFrame(unbound_frame, rfh);
  // frame_ is now unbound -> GetAssociatedLocalFrame() is falsy -> early
  // return (covers the false branch) without issuing the mojo call that hangs
  // the unit-test harness when the frame is bound.
  ASSERT_NO_FATAL_FAILURE(
      rfh->GetAllImage(1, "https://example.com/img.png", base::DoNothing()));
}

TEST_F(RenderFrameHostImplForIncludeTest, GetImageByXPath_WithFrame) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->GetImageByXPath(1, "/html/body/img[1]", base::DoNothing()));
}

#if BUILDFLAG(ARKWEB_MENU) || BUILDFLAG(IS_ARKWEB_EXT)
TEST_F(RenderFrameHostImplForIncludeTest, GetImageFromCache_BasicCall) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->GetImageFromCache("https://example.com/icon.png", base::DoNothing()));
}
#endif  // BUILDFLAG(ARKWEB_MENU) || BUILDFLAG(IS_ARKWEB_EXT)

#if BUILDFLAG(ARKWEB_PDF)
TEST_F(RenderFrameHostImplForIncludeTest, SetIsPDF_True) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->SetIsPDF(true));
}

TEST_F(RenderFrameHostImplForIncludeTest, SetIsPDF_False) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->SetIsPDF(false));
}
#endif  // BUILDFLAG(ARKWEB_PDF)

#if BUILDFLAG(ARKWEB_GET_SCROLL_OFFSET)
TEST_F(RenderFrameHostImplForIncludeTest, OnOverScrollOffsetChanged_BasicCall) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->OnOverScrollOffsetChanged(10.0f, 20.0f));
}
#endif  // BUILDFLAG(ARKWEB_GET_SCROLL_OFFSET)

#if BUILDFLAG(ARKWEB_BLANK_SCREEN_DETECTION)
TEST_F(RenderFrameHostImplForIncludeTest, SetBlankScreenDetectionConfig_Enable) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  std::vector<double> timing = {1.0, 2.0, 3.0};
  std::vector<int32_t> methods = {1, 2};
  ASSERT_NO_FATAL_FAILURE(rfh->SetBlankScreenDetectionConfig(true, timing, methods, 5));
}

TEST_F(RenderFrameHostImplForIncludeTest, SetBlankScreenDetectionConfig_Disable) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  std::vector<double> timing;
  std::vector<int32_t> methods;
  ASSERT_NO_FATAL_FAILURE(rfh->SetBlankScreenDetectionConfig(false, timing, methods, 0));
}

TEST_F(RenderFrameHostImplForIncludeTest, DetectBlankScreen_Disabled) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->DetectBlankScreen("https://example.com"));
}

TEST_F(RenderFrameHostImplForIncludeTest, DetectBlankScreen_Enabled) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  std::vector<double> timing = {1.0};
  std::vector<int32_t> methods = {1};
  rfh->SetBlankScreenDetectionConfig(true, timing, methods, 5);
  ASSERT_NO_FATAL_FAILURE(rfh->DetectBlankScreen("https://example.com"));
}

TEST_F(RenderFrameHostImplForIncludeTest, OnDetectedBlankScreen_BasicCall) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->OnDetectedBlankScreen("https://example.com", 1, 0));
}

TEST_F(RenderFrameHostImplForIncludeTest, OnDetectedBlankScreen_Enabled) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  std::vector<double> timing = {1.0};
  std::vector<int32_t> methods = {1};
  rfh->SetBlankScreenDetectionConfig(true, timing, methods, 5);
  ASSERT_NO_FATAL_FAILURE(rfh->OnDetectedBlankScreen("https://example.com", 1, 0));
}
#endif  // BUILDFLAG(ARKWEB_BLANK_SCREEN_DETECTION)

#if BUILDFLAG(ARKWEB_FIRST_SCREEN_PAINT)
TEST_F(RenderFrameHostImplForIncludeTest, OnFirstScreenPaint_BasicCall) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->OnFirstScreenPaint("https://example.com", 1000, 2000));
}
#endif  // BUILDFLAG(ARKWEB_FIRST_SCREEN_PAINT)

#if BUILDFLAG(ARKWEB_EXT_FREE_COPY)
TEST_F(RenderFrameHostImplForIncludeTest, NotifyContextMenuWillShow_BasicCall) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->NotifyContextMenuWillShow());
}
#endif  // BUILDFLAG(ARKWEB_EXT_FREE_COPY)

#if BUILDFLAG(IS_ARKWEB)
TEST_F(RenderFrameHostImplForIncludeTest, ExecuteJavaScriptExt_WithCallback) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  // fd ownership is transferred into the mojo platform handle; leak it on
  // purpose to avoid a double close.
  int fd = open("/dev/null", O_RDONLY);
  ASSERT_GE(fd, 0);
  ASSERT_NO_FATAL_FAILURE(
      rfh->ExecuteJavaScriptExt(fd, 16, base::DoNothing()));
}

TEST_F(RenderFrameHostImplForIncludeTest, ExecuteJavaScriptExt_WithoutCallback) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  int fd = open("/dev/null", O_RDONLY);
  ASSERT_GE(fd, 0);
  ASSERT_NO_FATAL_FAILURE(rfh->ExecuteJavaScriptExt(
      fd, 16, RenderFrameHost::JavaScriptResultCallback()));
}
#endif  // BUILDFLAG(IS_ARKWEB)

#if BUILDFLAG(ARKWEB_ERROR_PAGE)
namespace {
class StubNavigationClient : public mojom::NavigationClient {
 public:
  void CommitNavigation(
      blink::mojom::CommonNavigationParamsPtr common_params,
      blink::mojom::CommitNavigationParamsPtr request_params,
      network::mojom::URLResponseHeadPtr response_head,
      mojo::ScopedDataPipeConsumerHandle response_body,
      network::mojom::URLLoaderClientEndpointsPtr url_loader_client_endpoints,
      std::unique_ptr<blink::PendingURLLoaderFactoryBundle>
          subresource_loader_factories,
      std::optional<std::vector<blink::mojom::TransferrableURLLoaderPtr>>
          subresource_overrides,
      blink::mojom::ControllerServiceWorkerInfoPtr controller_service_worker_info,
      blink::mojom::ServiceWorkerContainerInfoForClientPtr container_info,
      mojo::PendingRemote<network::mojom::URLLoaderFactory>
          subresource_proxying_loader_factory,
      mojo::PendingRemote<network::mojom::URLLoaderFactory>
          keep_alive_loader_factory,
      mojo::PendingAssociatedRemote<blink::mojom::FetchLaterLoaderFactory>
          fetch_later_loader_factory,
      const blink::DocumentToken& document_token,
      const base::UnguessableToken& devtools_navigation_token,
      const base::Uuid& base_auction_nonce,
      const std::optional<std::vector<network::ParsedPermissionsPolicyDeclaration>>&
          permissions_policy,
      blink::mojom::PolicyContainerPtr policy_container,
      mojo::PendingRemote<blink::mojom::CodeCacheHost> code_cache_host,
      mojo::PendingRemote<blink::mojom::CodeCacheHost>
          code_cache_host_for_background,
      mojom::CookieManagerInfoPtr cookie_manager_info,
      mojom::StorageInfoPtr storage_info,
      CommitNavigationCallback callback) override {}

  void CommitFailedNavigation(
      blink::mojom::CommonNavigationParamsPtr common_params,
      blink::mojom::CommitNavigationParamsPtr request_params,
      bool has_stale_copy_in_cache,
      int32_t error_code,
      int32_t extended_error_code,
      const net::ResolveErrorInfo& resolve_error_info,
      const std::optional<std::string>& error_page_content,
      std::unique_ptr<blink::PendingURLLoaderFactoryBundle>
          subresource_loader_factories,
      const blink::DocumentToken& document_token,
      const base::UnguessableToken& devtools_navigation_token,
      blink::mojom::PolicyContainerPtr policy_container,
      mojom::AlternativeErrorPageOverrideInfoPtr alternative_error_page_info,
      CommitFailedNavigationCallback callback) override {}
};
}  // namespace

TEST_F(RenderFrameHostImplForIncludeTest, CommitFailedNavigation_GenericError) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  StubNavigationClient navigation_client;
  auto common_params = blink::mojom::CommonNavigationParams::New();
  auto commit_params = blink::mojom::CommitNavigationParams::New();
  net::ResolveErrorInfo resolve_error_info;
  blink::DocumentToken document_token;
  auto devtools_navigation_token = base::UnguessableToken::Create();
  auto policy_container = blink::mojom::PolicyContainer::New();
  ASSERT_NO_FATAL_FAILURE(rfh->CommitFailedNavigation(
      &navigation_client,
      nullptr,
      std::move(common_params),
      std::move(commit_params),
      false,
      net::ERR_FAILED,
      0,
      resolve_error_info,
      std::nullopt,
      nullptr,
      document_token,
      devtools_navigation_token,
      std::move(policy_container),
      nullptr,
      base::DoNothing()));
}

TEST_F(RenderFrameHostImplForIncludeTest,
       CommitFailedNavigation_HttpResponseCodeFailure) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  StubNavigationClient navigation_client;
  auto common_params = blink::mojom::CommonNavigationParams::New();
  auto commit_params = blink::mojom::CommitNavigationParams::New();
  commit_params->http_response_code = 404;
  net::ResolveErrorInfo resolve_error_info;
  blink::DocumentToken document_token;
  auto devtools_navigation_token = base::UnguessableToken::Create();
  auto policy_container = blink::mojom::PolicyContainer::New();
  ASSERT_NO_FATAL_FAILURE(rfh->CommitFailedNavigation(
      &navigation_client,
      nullptr,
      std::move(common_params),
      std::move(commit_params),
      false,
      net::ERR_HTTP_RESPONSE_CODE_FAILURE,
      0,
      resolve_error_info,
      std::nullopt,
      nullptr,
      document_token,
      devtools_navigation_token,
      std::move(policy_container),
      nullptr,
      base::DoNothing()));
}
#endif  // BUILDFLAG(ARKWEB_ERROR_PAGE)

#if BUILDFLAG(ARKWEB_CONSOLE_LOGGING)
TEST_F(RenderFrameHostImplForIncludeTest, DidAddMessageToConsoleV2_WithSourceId) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->DidAddMessageToConsoleV2(
      blink::mojom::ConsoleMessageLevel::kError,
      blink::mojom::ConsoleMessageSource::kJavaScript,
      u"test message",
      10,
      std::u16string(u"https://example.com/source.js"),
      std::u16string(u"Error: test\n    at test.js:1:1")));
}

TEST_F(RenderFrameHostImplForIncludeTest,
       DidAddMessageToConsoleV2_WithoutSourceId) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->DidAddMessageToConsoleV2(
      blink::mojom::ConsoleMessageLevel::kWarning,
      blink::mojom::ConsoleMessageSource::kNetwork,
      u"test message without source",
      20,
      std::nullopt,
      std::nullopt));
}
#endif  // BUILDFLAG(ARKWEB_CONSOLE_LOGGING)

#if BUILDFLAG(ARKWEB_EX_DOWNLOAD)
TEST_F(RenderFrameHostImplForIncludeTest, DownloadURLForOverrideUA_BasicCall) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  auto blink_params = blink::mojom::DownloadURLParams::New();
  blink_params->url = GURL("https://example.com/file.zip");
  download::DownloadUrlParameters parameters(GURL("https://example.com/file.zip"),
                                             TRAFFIC_ANNOTATION_FOR_TESTS);
  ASSERT_NO_FATAL_FAILURE(
      rfh->DownloadURLForOverrideUA(blink_params, &parameters));
}
#endif  // BUILDFLAG(ARKWEB_EX_DOWNLOAD)

#if BUILDFLAG(ARKWEB_READER_MODE)
TEST_F(RenderFrameHostImplForIncludeTest, GetNetErrorCode_BasicCall) {
  RenderFrameHostImpl* rfh = main_test_rfh();
  EXPECT_EQ(TestGetNetErrorCode(rfh), net::Error::OK);
}
#endif  // BUILDFLAG(ARKWEB_READER_MODE)

#if BUILDFLAG(ARKWEB_ACCESSIBILITY)
TEST_F(RenderFrameHostImplForIncludeTest, SendAccessibilityEvent_ChildFrame) {
  auto* child_frame = main_test_rfh()->AppendChild("a11y_child");
  ASSERT_NO_FATAL_FAILURE(
      child_frame->SendAccessibilityEvent(789, 3, "child frame argument"));
}

TEST_F(RenderFrameHostImplForIncludeTest, SendAccessibilityEvent_SecondCall) {
  int64_t accessibilityId = 456;
  int32_t eventType = 2;
  std::string argument = "second test";
  RenderFrameHostImpl* rfh = main_test_rfh();
  ASSERT_NO_FATAL_FAILURE(rfh->SendAccessibilityEvent(accessibilityId, eventType, argument));
    if (__llvm_profile_write_file) {
      __llvm_profile_write_file();
    }
}
#endif  // BUILDFLAG(ARKWEB_ACCESSIBILITY)

// Coverage-instrumented builds normally flush the LLVM counters from an
// atexit handler in the profile runtime, but the test process exit path does
// not run it. A global test environment dumps the whole accumulated counter
// state once every test has finished, regardless of the order in which the
// suites run. The weak symbol is null in non-instrumented builds, making
// this a no-op.
extern "C" __attribute__((weak)) int __llvm_profile_write_file(void);
namespace {
class CoverageFlushEnvironment : public testing::Environment {
 public:
  void TearDown() override {
    if (__llvm_profile_write_file) {
      __llvm_profile_write_file();
    }
  }
};

// Static initialization runs before main(), so the environment is
// registered before RUN_ALL_TESTS() and TearDown() runs after every test.
const bool kCoverageFlushRegistered = [] {
  testing::AddGlobalTestEnvironment(new CoverageFlushEnvironment);
  return true;
}();
}  // namespace

}  // namespace content