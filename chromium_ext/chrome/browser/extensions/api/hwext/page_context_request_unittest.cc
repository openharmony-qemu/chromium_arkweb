// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/hwext_api_service.h"

#include "base/base64.h"
#include "base/functional/bind.h"
#include "base/test/mock_log.h"
#include "base/test/scoped_feature_list.h"
#include "base/test/test_future.h"
#include "chrome/test/base/chrome_render_view_host_test_harness.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/test/navigation_simulator.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension_builder.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "pdf/buildflags.h"
#if BUILDFLAG(ENABLE_PDF)
#include "pdf/mojom/pdf.mojom.h"
#endif
#include "ui/gfx/geometry/rect.h"

namespace extensions::hwext {

class PageContextRequestTestPeer {
 public:
  static scoped_refptr<PageContextRequest> Hold(
      HwextApiService& service, content::WebContents& contents,
      scoped_refptr<const Extension> extension, PageContextRequest::Kind kind,
      PageContextRequest::Response response,
      base::RepeatingCallback<bool()> caller =
          base::BindRepeating([] { return true; })) {
    if (!service.HasCapacity(*extension, contents)) {
      return nullptr;
    }
    auto request = base::MakeRefCounted<PageContextRequest>(
        service.weak_factory_.GetWeakPtr(), service.context_, std::move(extension),
        contents, 1, kind, ::hwext::page_context::RequestedFields{},
        std::move(caller), std::move(response));
    service.requests_.push_back(request);
    request->StartInternal(base::BindOnce([] {}));
    return request;
  }
  static bool CanStart(HwextApiService& service, const Extension& extension,
                        content::WebContents& contents) {
    return service.HasCapacity(extension, contents);
  }
  static void Success(PageContextRequest& request) {
    request.Reply(base::Value::List());
    request.FinishWork();
  }
  static void CopyScreenshot(PageContextRequest& request) {
    request.CopyScreenshot();
  }
  static void PublishContent(PageContextRequest& request) {
    ::hwext::page_context::CollectedPageContext collected;
    collected.requested = {true, false, false};
    collected.inner_text = std::make_unique<content_extraction::InnerTextResult>();
    collected.inner_text->inner_text = "ordinary text";
    request.ContentReady(std::move(collected));
  }
#if BUILDFLAG(ENABLE_PDF)
  static void PublishPdf(PageContextRequest& request,
                         pdf::mojom::PdfListener::GetPdfBytesStatus status,
                         const std::vector<uint8_t>& bytes,
                         uint32_t page_count = 1) {
    request.PdfReady(status, bytes, page_count);
  }
#endif
};

class PageContextRequestTest : public ChromeRenderViewHostTestHarness {
 public:
  PageContextRequestTest()
      : ChromeRenderViewHostTestHarness(
            base::test::TaskEnvironment::TimeSource::MOCK_TIME) {}

 protected:
  using Kind = PageContextRequest::Kind;
  using Result = base::expected<base::Value::List, std::string>;
  void SetUp() override {
    ChromeRenderViewHostTestHarness::SetUp();
    extension_ = ExtensionBuilder("page")
                     .AddAPIPermission("hwext.pageContext")
                     .AddHostPermission("https://allowed.test/*")
                     .Build();
    ExtensionRegistry::Get(profile())->AddEnabled(extension_);
    NavigateAndCommit(GURL("https://allowed.test/"));
    service_ = std::make_unique<HwextApiService>(profile());
  }
  void TearDown() override {
    if (service_) {
      service_->Shutdown();
      service_.reset();
    }
    ChromeRenderViewHostTestHarness::TearDown();
  }
  std::unique_ptr<content::WebContents> OtherTab() {
    auto tab = content::WebContents::Create(
        content::WebContents::CreateParams(profile()));
    content::NavigationSimulator::NavigateAndCommitFromBrowser(
        tab.get(), GURL("https://allowed.test/"));
    return tab;
  }
  scoped_refptr<const Extension> extension_;
  std::unique_ptr<HwextApiService> service_;
};

TEST_F(PageContextRequestTest, BothKindsShareTwoSlotsAndActualTabOwnership) {
  auto other = OtherTab();
  auto third = OtherTab();
  base::test::TestFuture<Result> first_result;
  base::test::TestFuture<Result> second_result;
  auto first = PageContextRequestTestPeer::Hold(
      *service_, *web_contents(), extension_, Kind::kContent,
      first_result.GetCallback());
  auto second = PageContextRequestTestPeer::Hold(
      *service_, *other, extension_, Kind::kScreenshot,
      second_result.GetCallback());
  ASSERT_TRUE(first);
  ASSERT_TRUE(second);
  EXPECT_FALSE(PageContextRequestTestPeer::CanStart(*service_, *extension_, *third));
  auto another_extension = ExtensionBuilder("other").Build();
  EXPECT_FALSE(PageContextRequestTestPeer::CanStart(
      *service_, *another_extension, *web_contents()));
  // Both requests deliberately have tabId=1. Distinct actual tabs can coexist.
  PageContextRequestTestPeer::Success(*first);
  ASSERT_TRUE(first_result.Wait());
  EXPECT_TRUE(PageContextRequestTestPeer::CanStart(*service_, *extension_, *third));
  PageContextRequestTestPeer::Success(*second);
  EXPECT_FALSE(PageContextRequest::IsTabBusy(*web_contents()));
  EXPECT_FALSE(PageContextRequest::IsTabBusy(*other));
}

TEST_F(PageContextRequestTest, TimeoutRetainsQuotaUntilWorkFinishesAndDropsLateResult) {
  int responses = 0;
  std::string error;
  auto request = PageContextRequestTestPeer::Hold(
      *service_, *web_contents(), extension_, Kind::kScreenshot,
      base::BindOnce([&](Result result) {
        ++responses;
        ASSERT_FALSE(result.has_value());
        error = result.error();
      }));
  ASSERT_TRUE(request);
  auto late = request->GetWeakPtr();
  task_environment()->FastForwardBy(base::Seconds(30));
  EXPECT_TRUE(late);
  EXPECT_EQ(error, "timeout");
  EXPECT_TRUE(PageContextRequest::IsTabBusy(*web_contents()));
  EXPECT_FALSE(PageContextRequestTestPeer::CanStart(
      *service_, *extension_, *web_contents()));
  PageContextRequestTestPeer::Success(*request);
  EXPECT_EQ(responses, 1);
  EXPECT_FALSE(late);
  EXPECT_FALSE(PageContextRequest::IsTabBusy(*web_contents()));
}

TEST_F(PageContextRequestTest, NavigationInvalidatesResponseAndRetainsRunningWorkQuota) {
  base::test::TestFuture<Result> response;
  auto request = PageContextRequestTestPeer::Hold(
      *service_, *web_contents(), extension_, Kind::kContent,
      response.GetCallback());
  ASSERT_TRUE(request);
  NavigateAndCommit(GURL("https://allowed.test/next"));
  ASSERT_TRUE(response.Wait());
  EXPECT_EQ(response.Get().error(), "document_changed");
  EXPECT_TRUE(PageContextRequest::IsTabBusy(*web_contents()));
  PageContextRequestTestPeer::Success(*request);
  EXPECT_FALSE(PageContextRequest::IsTabBusy(*web_contents()));
}

TEST_F(PageContextRequestTest, LocalHtmlAndPdfRequireNativeFileAccessGrant) {
  auto allowed = ExtensionBuilder("file access")
                     .AddAPIPermission("hwext.pageContext")
                     .AddHostPermission("file:///*")
                     .AddFlags(Extension::ALLOW_FILE_ACCESS)
                     .Build();
  auto denied = ExtensionBuilder("no file access")
                    .AddAPIPermission("hwext.pageContext")
                    .AddHostPermission("file:///*")
                    .Build();
  for (const char* url : {"file:///page.html", "file:///page.pdf"}) {
    NavigateAndCommit(GURL(url));
    auto& frame = *web_contents()->GetPrimaryMainFrame();
    EXPECT_TRUE(PageContextRequest::CanReadFrame(*allowed, 1, frame));
    EXPECT_FALSE(PageContextRequest::CanReadFrame(*denied, 1, frame));
    EXPECT_FALSE(PageContextRequest::CanReadFrame(*extension_, 1, frame));
  }
}

TEST_F(PageContextRequestTest, RechecksPermissionBeforeDelivery) {
  base::test::TestFuture<Result> response;
  auto request = PageContextRequestTestPeer::Hold(
      *service_, *web_contents(), extension_, Kind::kContent,
      response.GetCallback());
  ASSERT_TRUE(request);
  auto active = extension_->permissions_data()->active_permissions().Clone();
  extension_->permissions_data()->SetPermissions(
      std::make_unique<PermissionSet>(), std::move(active));
  PageContextRequestTestPeer::Success(*request);
  ASSERT_TRUE(response.Wait());
  EXPECT_EQ(response.Get().error(), "permission_denied");
  EXPECT_FALSE(PageContextRequest::IsTabBusy(*web_contents()));
}

TEST_F(PageContextRequestTest, ContextShutdownRetainsSharedTabUntilWorkFinishes) {
  base::test::TestFuture<Result> response;
  auto request = PageContextRequestTestPeer::Hold(
      *service_, *web_contents(), extension_, Kind::kPdf, response.GetCallback());
  ASSERT_TRUE(request);
  service_->Shutdown();
  service_.reset();
  ASSERT_TRUE(response.Wait());
  EXPECT_EQ(response.Get().error(), "service_unavailable");
  PageContextRequestTestPeer::Success(*request);
  EXPECT_FALSE(PageContextRequest::IsTabBusy(*web_contents()));
}

TEST_F(PageContextRequestTest, MissingSurfaceReturnsCollectionError) {
  auto* view = web_contents()->GetRenderWidgetHostView();
  ASSERT_TRUE(view);
  view->SetBounds(gfx::Rect(0, 0, 100, 100));
  ASSERT_FALSE(view->IsSurfaceAvailableForCopy());
  base::test::TestFuture<Result> response;
  auto request = PageContextRequestTestPeer::Hold(
      *service_, *web_contents(), extension_, Kind::kScreenshot,
      response.GetCallback());
  ASSERT_TRUE(request);
  PageContextRequestTestPeer::CopyScreenshot(*request);
  ASSERT_TRUE(response.Wait());
  EXPECT_EQ(response.Get().error(), "collection_failed");
  EXPECT_FALSE(PageContextRequest::IsTabBusy(*web_contents()));
}

#if BUILDFLAG(ENABLE_PDF)
TEST_F(PageContextRequestTest,
       NativePdfBytesAndPageCountAreReturnedUnmodified) {
  base::test::TestFuture<Result> response;
  auto request =
      PageContextRequestTestPeer::Hold(*service_, *web_contents(), extension_,
                                       Kind::kPdf, response.GetCallback());
  ASSERT_TRUE(request);
  const std::string pdf_bytes = "%PDF-1.7\n/V (4111111111111111)\n%%EOF\n";
  PageContextRequestTestPeer::PublishPdf(
      *request, pdf::mojom::PdfListener::GetPdfBytesStatus::kSuccess,
      std::vector<uint8_t>(pdf_bytes.begin(), pdf_bytes.end()), 7);
  ASSERT_TRUE(response.Wait());
  ASSERT_TRUE(response.Get().has_value());
  ASSERT_EQ(response.Get()->size(), 1u);
  const auto& image = response.Get()->front().GetDict();
  ASSERT_TRUE(image.FindString("dataBase64"));
  std::string decoded;
  ASSERT_TRUE(base::Base64Decode(*image.FindString("dataBase64"), &decoded));
  EXPECT_EQ(decoded, pdf_bytes);
  EXPECT_EQ(image.FindInt("pageCount"), 7);
  EXPECT_FALSE(PageContextRequest::IsTabBusy(*web_contents()));
}

TEST_F(PageContextRequestTest, PdfFailuresAndSavedSizeLimitReleaseQuota) {
  using Status = pdf::mojom::PdfListener::GetPdfBytesStatus;
  struct Case {
    Status status;
    size_t byte_count;
    const char* error;
  };
  for (const auto& test :
       {Case{Status::kFailed, 0, "collection_failed"},
        Case{Status::kSizeLimitExceeded, 0, "size_limit_exceeded"},
        Case{Status::kSuccess, 0, "collection_failed"},
        Case{Status::kSuccess, 64 * 1024 * 1024 + 1, "size_limit_exceeded"}}) {
    SCOPED_TRACE(test.error);
    base::test::TestFuture<Result> response;
    auto request =
        PageContextRequestTestPeer::Hold(*service_, *web_contents(), extension_,
                                         Kind::kPdf, response.GetCallback());
    ASSERT_TRUE(request);
    PageContextRequestTestPeer::PublishPdf(
        *request, test.status, std::vector<uint8_t>(test.byte_count));
    ASSERT_TRUE(response.Wait());
    ASSERT_FALSE(response.Get().has_value());
    EXPECT_EQ(response.Get().error(), test.error);
    EXPECT_FALSE(PageContextRequest::IsTabBusy(*web_contents()));
  }
}

TEST_F(PageContextRequestTest, PdfTimeoutRetainsQuotaUntilNativeCallback) {
  base::test::TestFuture<Result> response;
  auto request =
      PageContextRequestTestPeer::Hold(*service_, *web_contents(), extension_,
                                       Kind::kPdf, response.GetCallback());
  ASSERT_TRUE(request);
  task_environment()->FastForwardBy(base::Seconds(30));
  ASSERT_TRUE(response.Wait());
  EXPECT_EQ(response.Get().error(), "timeout");
  EXPECT_TRUE(PageContextRequest::IsTabBusy(*web_contents()));
  PageContextRequestTestPeer::PublishPdf(
      *request, pdf::mojom::PdfListener::GetPdfBytesStatus::kSuccess,
      {'p', 'd', 'f'});
  EXPECT_EQ(response.Get().error(), "timeout");
  EXPECT_FALSE(PageContextRequest::IsTabBusy(*web_contents()));
}
#endif

TEST_F(PageContextRequestTest, CallerLossIsRecheckedAtPublication) {
  bool caller_alive = true;
  base::test::TestFuture<Result> response;
  auto request = PageContextRequestTestPeer::Hold(
      *service_, *web_contents(), extension_, Kind::kContent,
      response.GetCallback(), base::BindRepeating([&] { return caller_alive; }));
  ASSERT_TRUE(request);
  caller_alive = false;
  PageContextRequestTestPeer::Success(*request);
  ASSERT_TRUE(response.Wait());
  EXPECT_EQ(response.Get().error(), "service_unavailable");
  PageContextRequestTestPeer::Success(*request);
  EXPECT_FALSE(PageContextRequest::IsTabBusy(*web_contents()));
}

TEST_F(PageContextRequestTest, DiagnosticsIdentifyStagesWithoutPageValues) {
  using ::testing::_;
  using ::testing::AnyNumber;
  using ::testing::HasSubstr;
  using ::testing::Return;
  base::test::MockLog log;
  EXPECT_CALL(log, Log(_, _, _, _, _)).Times(AnyNumber()).WillRepeatedly(Return(false));
  EXPECT_CALL(log, Log(_, _, _, _, HasSubstr("raw-private-title"))).Times(0);
  const std::string prefix = "PAGE tab=1 extension=" + extension_->id() + " phase=";
  EXPECT_CALL(log, Log(_, _, _, _, HasSubstr(prefix + "admission"))).Times(1);
  EXPECT_CALL(log, Log(_, _, _, _, HasSubstr(prefix + "redaction status=completed"))).Times(1);
  EXPECT_CALL(log, Log(_, _, _, _, HasSubstr(prefix + "converter status=ok"))).Times(1);
  EXPECT_CALL(log, Log(_, _, _, _, HasSubstr(prefix + "response status=ok"))).Times(1);
  log.StartCapturingLogs();
  base::test::TestFuture<Result> response;
  auto request = PageContextRequestTestPeer::Hold(
      *service_, *web_contents(), extension_, Kind::kContent,
      response.GetCallback());
  ASSERT_TRUE(request);
  PageContextRequestTestPeer::PublishContent(*request);
  ASSERT_TRUE(response.Wait());
  ASSERT_TRUE(response.Get().has_value());
}

}  // namespace extensions::hwext
