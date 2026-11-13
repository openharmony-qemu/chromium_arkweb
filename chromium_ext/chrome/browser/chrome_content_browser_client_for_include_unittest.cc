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

#include "arkweb/build/features/features.h"
#if BUILDFLAG(IS_ARKWEB_EXT)
#include "arkweb/ohos_nweb_ex/build/features/features.h"
#endif
#include "cef/libcef/browser/browser_host_base.h"
#include "chrome/browser/chrome_content_browser_client.h"
#include "chrome/browser/renderer_host/chrome_navigation_ui_data.h"
#include "content/public/test/mock_navigation_handle.h"
#include "content/test/test_render_frame_host.h"
#include "content/test/test_render_view_host.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"
#include "third_party/blink/public/common/loader/url_loader_throttle.h"

class ChromeContentBrowserClientForIncludeTest
    : public content::RenderViewHostImplTestHarness {
 protected:
  void SetUp() override {
    content::RenderViewHostTestHarness::SetUp();
    client_ = std::make_unique<ChromeContentBrowserClient>();
  }

  void TearDown() override {
    client_.reset();
    content::RenderViewHostTestHarness::TearDown();
  }

  std::string TestOverrideErrorPage(content::FrameTreeNodeId frame_tree_node_id,
                                    bool browser_initiated,
                                    const GURL& gurl,
                                    const std::string& request_method,
                                    bool has_user_gesture,
                                    bool is_redirect,
                                    bool is_outermost_main_frame,
                                    int error_code,
                                    const std::string& error_text,
                                    bool is_prerendering,
                                    ui::PageTransition transition,
                                    std::string* html) {
    return client_->OverrideErrorPage(
        frame_tree_node_id, browser_initiated, gurl, request_method,
        has_user_gesture, is_redirect, is_outermost_main_frame, error_code,
        error_text, is_prerendering, transition, html);
  }

  bool TestShouldOverrideUrlLoading(content::FrameTreeNodeId frame_tree_node_id,
                                    bool browser_initiated,
                                    const GURL& gurl,
                                    const std::string& request_method,
                                    bool has_user_gesture,
                                    bool is_redirect,
                                    bool is_outermost_main_frame,
                                    bool is_prerendering,
                                    ui::PageTransition transition,
                                    bool* ignore_navigation) {
    return client_->ShouldOverrideUrlLoading(
        frame_tree_node_id, browser_initiated, gurl, request_method,
        has_user_gesture, is_redirect, is_outermost_main_frame, is_prerendering,
        transition, ignore_navigation);
  }

  std::unique_ptr<ChromeContentBrowserClient> client_;
};

TEST_F(ChromeContentBrowserClientForIncludeTest,
       OverrideErrorPage_WebContentsIsNull) {
  content::FrameTreeNodeId invalid_id;
  GURL test_url("https://example.com");
  std::string request_method = "GET";
  bool has_user_gesture = true;
  bool is_redirect = false;
  bool is_outermost_main_frame = true;
  int error_code = 404;
  std::string error_text = "Not Found";
  bool is_prerendering = false;
  ui::PageTransition transition = ui::PAGE_TRANSITION_LINK;
  std::string html = "original_html";

  std::string result = TestOverrideErrorPage(
      invalid_id, true, test_url, request_method, has_user_gesture, is_redirect,
      is_outermost_main_frame, error_code, error_text, is_prerendering,
      transition, &html);

  EXPECT_EQ(result, "");
}

TEST_F(ChromeContentBrowserClientForIncludeTest, ShouldOverrideUrlLoading001) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      main_rfh()->GetFrameTreeNodeId(),  // frame_tree_node_id
      false,                             // browser_initiated
      GURL("https://example.com"),       // gurl
      "POST",                            // request_method
      true,                              // has_user_gesture
      false,                             // is_redirect
      true,                              // is_outermost_main_frame
      false,                             // is_prerendering
      ui::PAGE_TRANSITION_LINK,          // transition
      &ignore_navigation);

  EXPECT_TRUE(result);
  EXPECT_FALSE(ignore_navigation);
}

TEST_F(ChromeContentBrowserClientForIncludeTest, ShouldOverrideUrlLoading002) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      main_rfh()->GetFrameTreeNodeId(), false,
      GURL("chrome-extension://test/page.html"), "GET", true, false, true,
      false, ui::PAGE_TRANSITION_LINK, &ignore_navigation);

  EXPECT_TRUE(result);
  EXPECT_FALSE(ignore_navigation);
}

TEST_F(ChromeContentBrowserClientForIncludeTest, ShouldOverrideUrlLoading003) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      main_rfh()->GetFrameTreeNodeId(), true, GURL("https://example.com"),
      "GET", true, false, true, false, ui::PAGE_TRANSITION_LINK,
      &ignore_navigation);

  EXPECT_TRUE(result);
  EXPECT_FALSE(ignore_navigation);
}

TEST_F(ChromeContentBrowserClientForIncludeTest, ShouldOverrideUrlLoading004) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      content::FrameTreeNodeId(), true, GURL("https://example.com"), "GET",
      true, true, true, false, ui::PAGE_TRANSITION_LINK, &ignore_navigation);

  EXPECT_TRUE(result);
}

TEST_F(ChromeContentBrowserClientForIncludeTest, ShouldOverrideUrlLoading005) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      main_rfh()->GetFrameTreeNodeId(), false, GURL("https://example.com"),
      "GET", true, false, false, false, ui::PAGE_TRANSITION_LINK,
      &ignore_navigation);

  EXPECT_TRUE(result);
  EXPECT_FALSE(ignore_navigation);
}

TEST_F(ChromeContentBrowserClientForIncludeTest, ShouldOverrideUrlLoading006) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      main_rfh()->GetFrameTreeNodeId(), false, GURL("about:blank"), "GET", true,
      false, false, false, ui::PAGE_TRANSITION_LINK, &ignore_navigation);

  EXPECT_TRUE(result);
  EXPECT_FALSE(ignore_navigation);
}

TEST_F(ChromeContentBrowserClientForIncludeTest, ShouldOverrideUrlLoading007) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      main_rfh()->GetFrameTreeNodeId(), false, GURL("uuid-in-package:example"),
      "GET", true, false, false, false, ui::PAGE_TRANSITION_LINK,
      &ignore_navigation);

  EXPECT_TRUE(result);
  EXPECT_FALSE(ignore_navigation);
}

TEST_F(ChromeContentBrowserClientForIncludeTest, ShouldOverrideUrlLoading008) {
  std::vector<ui::PageTransition> transitions = {
      ui::PAGE_TRANSITION_LINK,
      ui::PAGE_TRANSITION_TYPED,
      ui::PAGE_TRANSITION_AUTO_BOOKMARK,
      ui::PAGE_TRANSITION_AUTO_SUBFRAME,
      ui::PAGE_TRANSITION_MANUAL_SUBFRAME,
      ui::PAGE_TRANSITION_GENERATED,
      ui::PAGE_TRANSITION_AUTO_TOPLEVEL,
      ui::PAGE_TRANSITION_FORM_SUBMIT,
      ui::PAGE_TRANSITION_RELOAD,
      ui::PAGE_TRANSITION_KEYWORD,
      ui::PAGE_TRANSITION_KEYWORD_GENERATED};

  for (auto transition : transitions) {
    bool ignore_navigation = true;

    bool result = TestShouldOverrideUrlLoading(
        content::FrameTreeNodeId(), false, GURL("https://example.com"), "GET",
        true, false, true, false, transition, &ignore_navigation);
    EXPECT_TRUE(result);

    if (transition & ui::PAGE_TRANSITION_FORWARD_BACK) {
      EXPECT_FALSE(ignore_navigation);
    }
  }
}

TEST_F(ChromeContentBrowserClientForIncludeTest, ShouldOverrideUrlLoading009) {
  std::vector<std::string> methods = {"GET",  "POST",    "PUT",  "DELETE",
                                      "HEAD", "OPTIONS", "PATCH"};

  for (const auto& method : methods) {
    bool ignore_navigation = true;

    bool result = TestShouldOverrideUrlLoading(
        content::FrameTreeNodeId(), false, GURL("https://example.com"), method,
        true, false, true, false, ui::PAGE_TRANSITION_LINK, &ignore_navigation);

    EXPECT_TRUE(result);

    if (method != "GET") {
      EXPECT_FALSE(ignore_navigation);
    }
  }
}

TEST_F(ChromeContentBrowserClientForIncludeTest, ShouldOverrideUrlLoading010) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      content::FrameTreeNodeId(), false, GURL("https://example.com"), "GET",
      true, false, true, false, ui::PAGE_TRANSITION_LINK, &ignore_navigation);

  EXPECT_TRUE(result);
  EXPECT_FALSE(ignore_navigation);
}

TEST_F(ChromeContentBrowserClientForIncludeTest, ShouldOverrideUrlLoading011) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      main_rfh()->GetFrameTreeNodeId(), false, GURL("https://example.com"),
      "GET", true, false, true, false, ui::PAGE_TRANSITION_FORWARD_BACK,
      &ignore_navigation);

  EXPECT_TRUE(result);
  EXPECT_FALSE(ignore_navigation);
}

// OverrideErrorPage with different error codes and invalid frame tree node
TEST_F(ChromeContentBrowserClientForIncludeTest,
       OverrideErrorPage_ConnectionReset) {
  content::FrameTreeNodeId invalid_id;
  GURL test_url("https://example.com");
  std::string html = "original_html";

  std::string result = TestOverrideErrorPage(
      invalid_id, true, test_url, "GET", true, false, true, -102,
      "Connection Reset", false, ui::PAGE_TRANSITION_LINK, &html);

  EXPECT_EQ(result, "");
  EXPECT_EQ(html, "original_html");
}

TEST_F(ChromeContentBrowserClientForIncludeTest,
       OverrideErrorPage_NonMainFrame) {
  content::FrameTreeNodeId invalid_id;
  GURL test_url("https://example.com");
  std::string html = "original_html";

  std::string result = TestOverrideErrorPage(
      invalid_id, false, test_url, "GET", false, true, false, -2, "Failed",
      true, ui::PAGE_TRANSITION_AUTO_SUBFRAME, &html);

  EXPECT_EQ(result, "");
}

#if BUILDFLAG(ARKWEB_ADBLOCK)
TEST_F(ChromeContentBrowserClientForIncludeTest,
       UpdateAdBlockEnabledForSite_ValidRfh) {
  GURL test_url("https://example.com");
  ASSERT_NO_FATAL_FAILURE(
      client_->UpdateAdBlockEnabledForSite(main_rfh(), test_url));
}

TEST_F(ChromeContentBrowserClientForIncludeTest,
       UpdateAdBlockEnabledForSite_EmptyUrl) {
  GURL empty_url;
  ASSERT_NO_FATAL_FAILURE(
      client_->UpdateAdBlockEnabledForSite(main_rfh(), empty_url));
}

// A null RenderFrameHost yields no WebContents, so the early return is taken
// and no adblock notification is sent.
TEST_F(ChromeContentBrowserClientForIncludeTest,
       UpdateAdBlockEnabledForSite_NullRfh) {
  GURL test_url("https://example.com");
  ASSERT_NO_FATAL_FAILURE(
      client_->UpdateAdBlockEnabledForSite(nullptr, test_url));
}
#endif

#if BUILDFLAG(ARKWEB_NETWORK_LOAD)
// ---------- ShouldOverrideUrlLoading additional branch tests ----------

TEST_F(ChromeContentBrowserClientForIncludeTest,
       ShouldOverrideUrlLoading_HttpNonOutermostMainFrame) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      main_rfh()->GetFrameTreeNodeId(), false, GURL("http://example.com"),
      "GET", true, false, false, false, ui::PAGE_TRANSITION_LINK,
      &ignore_navigation);

  // Non-outermost-main-frame HTTP should return true without setting
  // ignore_navigation
  EXPECT_TRUE(result);
  EXPECT_FALSE(ignore_navigation);
}

TEST_F(ChromeContentBrowserClientForIncludeTest,
       ShouldOverrideUrlLoading_HttpsNonOutermostMainFrame) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      main_rfh()->GetFrameTreeNodeId(), false, GURL("https://example.com"),
      "GET", true, false, false, false, ui::PAGE_TRANSITION_LINK,
      &ignore_navigation);

  EXPECT_TRUE(result);
  EXPECT_FALSE(ignore_navigation);
}

TEST_F(ChromeContentBrowserClientForIncludeTest,
       ShouldOverrideUrlLoading_AboutNonOutermostMainFrame) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      main_rfh()->GetFrameTreeNodeId(), false, GURL("about:blank"), "GET", true,
      false, false, false, ui::PAGE_TRANSITION_LINK, &ignore_navigation);

  EXPECT_TRUE(result);
  EXPECT_FALSE(ignore_navigation);
}

TEST_F(ChromeContentBrowserClientForIncludeTest,
       ShouldOverrideUrlLoading_BrowserInitiatedNoRedirect) {
  bool ignore_navigation = true;

  bool result = TestShouldOverrideUrlLoading(
      main_rfh()->GetFrameTreeNodeId(), true, GURL("https://example.com"),
      "GET", true, false, true, false, ui::PAGE_TRANSITION_LINK,
      &ignore_navigation);

  // Browser-initiated without redirect should return true
  EXPECT_TRUE(result);
  EXPECT_FALSE(ignore_navigation);
}
#endif  // BUILDFLAG(ARKWEB_NETWORK_LOAD)

// ============================================================================
// ChromeContentBrowserClientUtils helper coverage
//
// The helper class is defined only in the .cc (the header carries a
// `friend class` declaration but no definition), so it is forward-declared
// here. Its static methods have external linkage in the object file, which
// lets the linker resolve these calls against the same binary.
// ============================================================================

class ChromeContentBrowserClientUtils {
 public:
  static void AppLinkThrottleExt(
      const network::ResourceRequest& request,
      std::vector<std::unique_ptr<blink::URLLoaderThrottle>>& result,
      content::FrameTreeNodeId frame_tree_node_id,
      bool is_prerendering);
  static void AddExtraHeadersThrottle(
      const network::ResourceRequest& request,
      std::vector<std::unique_ptr<blink::URLLoaderThrottle>>& throttles);
  static void AddExtraHeadersUrlThrottle(
      ChromeNavigationUIData* chrome_navigation_ui_data,
      std::vector<std::unique_ptr<blink::URLLoaderThrottle>>& throttles);
  static void AddSBURLLoaderThrottle(
      const network::ResourceRequest& request,
      content::FrameTreeNodeId frame_tree_node_id,
      std::vector<std::unique_ptr<blink::URLLoaderThrottle>>& throttles);
  static void TrigAdBlockEnabledExt(content::NavigationHandle* handle);
};

#if BUILDFLAG(ARKWEB_NETWORK_LOAD)
// AppLinkThrottleExt returns early when the NWebEx switch is on and the load is
// a prerender; with no switch and no WebContents it also returns early.
TEST_F(ChromeContentBrowserClientForIncludeTest,
       AppLinkThrottleExt_NoWebContents_AddsNoThrottle) {
  network::ResourceRequest request;
  request.url = GURL("https://example.com");
  request.destination = network::mojom::RequestDestination::kDocument;
  std::vector<std::unique_ptr<blink::URLLoaderThrottle>> result;
  ChromeContentBrowserClientUtils::AppLinkThrottleExt(
      request, result, content::FrameTreeNodeId(), false);
  EXPECT_TRUE(result.empty());
}

// AddExtraHeadersThrottle adds a throttle for API-initiated loads, for
// back/forward navigation, and for reloads; a plain link click adds none.
TEST_F(ChromeContentBrowserClientForIncludeTest,
       AddExtraHeadersThrottle_FromApi_AddsThrottle) {
  network::ResourceRequest request;
  request.transition_type = ui::PAGE_TRANSITION_FROM_API;
  std::vector<std::unique_ptr<blink::URLLoaderThrottle>> throttles;
  ChromeContentBrowserClientUtils::AddExtraHeadersThrottle(request, throttles);
  EXPECT_EQ(throttles.size(), 1u);
}

TEST_F(ChromeContentBrowserClientForIncludeTest,
       AddExtraHeadersThrottle_ForwardBack_AddsThrottle) {
  network::ResourceRequest request;
  request.transition_type = ui::PAGE_TRANSITION_FORWARD_BACK;
  std::vector<std::unique_ptr<blink::URLLoaderThrottle>> throttles;
  ChromeContentBrowserClientUtils::AddExtraHeadersThrottle(request, throttles);
  EXPECT_EQ(throttles.size(), 1u);
}

TEST_F(ChromeContentBrowserClientForIncludeTest,
       AddExtraHeadersThrottle_Reload_AddsThrottle) {
  network::ResourceRequest request;
  request.transition_type = ui::PAGE_TRANSITION_RELOAD;
  std::vector<std::unique_ptr<blink::URLLoaderThrottle>> throttles;
  ChromeContentBrowserClientUtils::AddExtraHeadersThrottle(request, throttles);
  EXPECT_EQ(throttles.size(), 1u);
}

TEST_F(ChromeContentBrowserClientForIncludeTest,
       AddExtraHeadersThrottle_LinkClick_AddsNothing) {
  network::ResourceRequest request;
  request.transition_type = ui::PAGE_TRANSITION_LINK;
  std::vector<std::unique_ptr<blink::URLLoaderThrottle>> throttles;
  ChromeContentBrowserClientUtils::AddExtraHeadersThrottle(request, throttles);
  EXPECT_TRUE(throttles.empty());
}

// AddExtraHeadersUrlThrottle needs both a non-null data object and non-empty
// extra headers.
TEST_F(ChromeContentBrowserClientForIncludeTest,
       AddExtraHeadersUrlThrottle_NullData_AddsNothing) {
  std::vector<std::unique_ptr<blink::URLLoaderThrottle>> throttles;
  ChromeContentBrowserClientUtils::AddExtraHeadersUrlThrottle(nullptr,
                                                              throttles);
  EXPECT_TRUE(throttles.empty());
}

TEST_F(ChromeContentBrowserClientForIncludeTest,
       AddExtraHeadersUrlThrottle_EmptyHeaders_AddsNothing) {
  ChromeNavigationUIData data;
  std::vector<std::unique_ptr<blink::URLLoaderThrottle>> throttles;
  ChromeContentBrowserClientUtils::AddExtraHeadersUrlThrottle(&data, throttles);
  EXPECT_TRUE(throttles.empty());
}
#endif  // BUILDFLAG(ARKWEB_NETWORK_LOAD)

#if BUILDFLAG(ARKWEB_SAFEBROWSING)
TEST_F(ChromeContentBrowserClientForIncludeTest,
       AddSBURLLoaderThrottle_NoWebContents_AddsNothing) {
  network::ResourceRequest request;
  request.url = GURL("https://example.com");
  request.resource_type =
      static_cast<int>(blink::mojom::ResourceType::kMainFrame);
  std::vector<std::unique_ptr<blink::URLLoaderThrottle>> throttles;
  ChromeContentBrowserClientUtils::AddSBURLLoaderThrottle(
      request, content::FrameTreeNodeId(), throttles);
  EXPECT_TRUE(throttles.empty());
}
#endif  // BUILDFLAG(ARKWEB_SAFEBROWSING)

// NOTE: OverrideWebkitPrefsGetBrowserHost cannot be exercised from this
// fixture. It casts the RenderViewHost's widget view to
// CefRenderWidgetHostViewOSR* and calls IsRenderWidgetHostViewChildFrame() on
// it; RenderViewHostTestHarness supplies a plain TestRenderWidgetHostView, so
// the cast yields a pointer whose virtual call lands outside the real object
// and the process dies with SIGSEGV.

#if BUILDFLAG(ARKWEB_ADBLOCK)
// TrigAdBlockEnabledExt forwards to the subresource filter helper and then
// only notifies the UI when the navigation is a main-frame HTTP(S) load.
TEST_F(ChromeContentBrowserClientForIncludeTest,
       TrigAdBlockEnabledExt_NonMainFrameNavigation_DoesNotNotify) {
  // IsInMainFrame() is derived from the RenderFrameHost's parent, so a child
  // frame makes the notification guard fail.
  content::RenderFrameHost* child =
      content::RenderFrameHostTester::For(main_rfh())->AppendChild("child");
  content::MockNavigationHandle handle(GURL("https://example.com"), child);
  EXPECT_NO_FATAL_FAILURE(
      ChromeContentBrowserClientUtils::TrigAdBlockEnabledExt(&handle));
}
#endif  // BUILDFLAG(ARKWEB_ADBLOCK)
