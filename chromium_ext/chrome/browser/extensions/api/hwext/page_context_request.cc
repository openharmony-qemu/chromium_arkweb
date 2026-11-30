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

#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/page_context_request.h"

#include <algorithm>
#include <utility>

#include "base/base64.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/logging.h"
#include "base/task/thread_pool.h"
#if BUILDFLAG(ENABLE_PDF)
#include "components/pdf/browser/pdf_document_helper.h"
#endif
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/permissions/permissions_data.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "ui/gfx/geometry/size_conversions.h"
#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/hwext_api_service.h"
#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/typed_dict_converter.h"
#include "arkweb/chromium_ext/components/hwext/page_context/features.h"
#include "arkweb/chromium_ext/content/browser/page_context/page_context_capture_support.h"
#include "arkweb/chromium_ext/content/browser/renderer_host/page_context_popup_capture.h"

namespace extensions::hwext {
namespace {

#if BUILDFLAG(ENABLE_PDF)
// Match the native Glic context API's default PDF size limit.
constexpr uint32_t kPdfSizeLimit = 64 * 1024 * 1024;
#endif

class TabCapture : public content::WebContentsUserData<TabCapture> {
 public:
  base::WeakPtr<PageContextRequest> request;

 private:
  friend class content::WebContentsUserData<TabCapture>;
  explicit TabCapture(content::WebContents* contents)
      : content::WebContentsUserData<TabCapture>(*contents) {}
  WEB_CONTENTS_USER_DATA_KEY_DECL();
};
WEB_CONTENTS_USER_DATA_KEY_IMPL(TabCapture);

double CapturedAt() {
  return base::Time::Now().InMillisecondsFSinceUnixEpochIgnoringNull();
}

}  // namespace

PageContextRequest::PageContextRequest(
    base::WeakPtr<HwextApiService> service, content::BrowserContext* context,
    scoped_refptr<const Extension> extension, content::WebContents& contents,
    int tab_id, Kind kind, ::hwext::page_context::RequestedFields fields,
    base::RepeatingCallback<bool()> caller_current,
    Response response)
    : base::RefCountedDeleteOnSequence<PageContextRequest>(
          base::SequencedTaskRunner::GetCurrentDefault()),
      content::WebContentsObserver(&contents),
      service_(std::move(service)),
      context_(context),
      extension_(std::move(extension)),
      tab_id_(tab_id), kind_(kind), fields_(fields),
      caller_current_(std::move(caller_current)),
      deadline_(base::TimeTicks::Now() + base::Seconds(30)),
      response_(std::move(response)) {}

PageContextRequest::~PageContextRequest() = default;

bool PageContextRequest::IsTabBusy(content::WebContents& contents) {
  auto* owner = TabCapture::FromWebContents(&contents);
  return owner && owner->request;
}

base::WeakPtr<PageContextRequest> PageContextRequest::GetWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

void PageContextRequest::Start() {
  StartInternal({});
}

void PageContextRequest::StartInternal(base::OnceClosure producer_for_testing) {
  TabCapture::CreateForWebContents(web_contents());
  TabCapture::FromWebContents(web_contents())->request = GetWeakPtr();
  web_contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
      [this](content::RenderFrameHost* frame) {
        if (!frame->IsActive()) {
          return;
        }
        ::hwext::page_context::ContentFrame identity;
        identity.host = frame->GetGlobalId();
        identity.frame = frame->GetFrameToken();
        identity.document = content::GetPageContextDocumentToken(*frame);
        if (kind_ != Kind::kPdf) {
          identity.payment_fields =
              ::hwext::page_context::GetPageContextPaymentFields(*frame);
        }
        if (auto* parent = frame->GetParentOrOuterDocumentOrEmbedder()) {
          identity.parent = parent->GetFrameToken();
        }
        identity.accessible = CanReadFrame(*extension_, tab_id_, *frame);
        documents_.push_back({std::move(identity), frame->GetWeakDocumentPtr()});
      });
  if (!documents_.empty()) {
    document_id_ = documents_.front().identity.document.ToString();
    origin_ = web_contents()->GetPrimaryMainFrame()
                  ->GetLastCommittedOrigin().Serialize();
  }
  timer_.Start(FROM_HERE, base::Seconds(30),
               base::BindOnce(&PageContextRequest::Cancel, GetWeakPtr(),
                              "timeout"));
  LOG(INFO) << "PAGE tab=" << tab_id_ << " extension=" << extension_->id()
            << " phase=admission kind=" << static_cast<int>(kind_);
  if (Validate()) {
    work_pending_ = true;
    if (producer_for_testing) {
      std::move(producer_for_testing).Run();
    } else if (kind_ == Kind::kContent) {
      std::vector<::hwext::page_context::ContentFrame> frames;
      for (const auto& document : documents_) {
        frames.push_back(document.identity);
      }
      LOG(INFO) << "PAGE tab=" << tab_id_ << " extension=" << extension_->id()
                << " phase=fetcher";
      ::hwext::page_context::CollectPageContext(
          *web_contents(), fields_, std::move(frames),
          base::BindOnce(&PageContextRequest::ContentReady,
                         base::WrapRefCounted(this)));
    } else if (kind_ == Kind::kScreenshot) {
      CopyScreenshot();
    } else {
      StartPdf();
    }
  }
}

bool PageContextRequest::CanReadFrame(const Extension& extension, int tab_id,
                                      content::RenderFrameHost& frame) {
  if (!frame.IsActive() || frame.GetLastCommittedOrigin().opaque()) {
    return false;
  }
  GURL url = frame.GetLastCommittedURL();
  if (url.IsAboutBlank() || url.IsAboutSrcdoc()) {
    url = frame.GetLastCommittedOrigin().GetURL();
  }
  return extension.permissions_data()->GetPageAccess(url, tab_id, nullptr) ==
         PermissionsData::PageAccess::kAllowed;
}

void PageContextRequest::CheckAccess() {
  if (!response_) {
    return;
  }
  if (!context_ ||
      ExtensionRegistry::Get(context_)->enabled_extensions().GetByID(
          extension_->id()) != extension_.get() ||
      !extension_->permissions_data()->HasAPIPermission("hwext.pageContext")) {
    Cancel("permission_denied");
    return;
  }
  if (!caller_current_.Run()) {
    Cancel("service_unavailable");
    return;
  }
  for (size_t i = 0; i < documents_.size(); ++i) {
    const auto& doc = documents_[i];
    if (i != 0 &&
        (kind_ != Kind::kContent || !doc.identity.accessible)) {
      continue;
    }
    if (auto* frame = doc.weak.AsRenderFrameHostIfValid();
        frame && !CanReadFrame(*extension_, tab_id_, *frame)) {
      Cancel("permission_denied");
      return;
    }
  }
}

bool PageContextRequest::Validate() {
  auto keep_alive = base::WrapRefCounted(this);
  if (!response_) {
    return false;
  }
  if (!base::FeatureList::IsEnabled(::hwext::kPageContext)) {
    Cancel("service_unavailable");
    return false;
  }
  if (!web_contents() || documents_.empty()) {
    Cancel("document_changed");
    return false;
  }
  if (base::TimeTicks::Now() >= deadline_) {
    Cancel("timeout");
    return false;
  }
  for (size_t i = 0; i < documents_.size(); ++i) {
    const auto& doc = documents_[i];
    if (i && (kind_ != Kind::kContent || !doc.identity.accessible)) {
      continue;
    }
    auto* frame = doc.weak.AsRenderFrameHostIfValid();
    if (!frame || !frame->IsActive()) {
      Cancel("document_changed");
      return false;
    }
  }
  CheckAccess();
  return !!response_;
}

void PageContextRequest::ContentReady(
    ::hwext::page_context::CollectedPageContext collected) {
  base::ScopedClosureRunner done(base::BindOnce(
      &PageContextRequest::FinishWork, base::WrapRefCounted(this)));
  if (!response_ || !Validate()) {
    return;
  }
  LOG(INFO) << "PAGE tab=" << tab_id_ << " extension=" << extension_->id()
            << " phase=redaction status="
            << (collected.inner_text || collected.apc.has_value()
                    ? "completed" : "unavailable");
  auto typed = ToTypedPageContext(std::move(collected), tab_id_, document_id_,
                                 origin_, CapturedAt());
  LOG(INFO) << "PAGE tab=" << tab_id_ << " extension=" << extension_->id()
            << " phase=converter status="
            << (typed.has_value() ? "ok" : "failed");
  if (!typed.has_value()) {
    Reply(base::unexpected(std::string(api::hwext_page_context::ToString(
        typed.error()))));
    return;
  }
  Reply(api::hwext_page_context::GetPageContext::Results::Create(*typed));
}

void PageContextRequest::CopyScreenshot() {
  auto* view = web_contents()->GetRenderWidgetHostView();
  if (!view || !view->IsSurfaceAvailableForCopy()) {
    Reply(base::unexpected("collection_failed"));
    FinishWork();
    return;
  }
  LOG(INFO) << "PAGE tab=" << tab_id_ << " extension=" << extension_->id()
            << " phase=fetcher kind=screenshot";
  std::vector<::hwext::page_context::ContentFrame> frames;
  for (const auto& document : documents_) {
    frames.push_back(document.identity);
  }
  ::hwext::page_context::CollectPageContext(
      *web_contents(), {false, true, false}, std::move(frames),
      base::BindOnce(&PageContextRequest::ScreenshotGeometryReady,
                     base::WrapRefCounted(this)));
}

void PageContextRequest::ScreenshotGeometryReady(
    ::hwext::page_context::CollectedPageContext collected) {
  if (!Validate()) {
    FinishWork();
    return;
  }
  auto* view = web_contents()->GetRenderWidgetHostView();
  if (!collected.apc.has_value() || !collected.apc->metadata || !view) {
    Reply(base::unexpected("collection_failed"));
    FinishWork();
    return;
  }
  // Native APC uses Blink pixels; its viewport proto is in DIPs. The page is
  // assumed stable while geometry and the native surface copy are collected.
  const auto& viewport = collected.apc->proto.viewport_geometry();
  const gfx::Size pixel_viewport = gfx::ScaleToCeiledSize(
      gfx::Size(viewport.width(), viewport.height()), view->GetDeviceScaleFactor());
  content::CopyPageContextScreenshot(
      *web_contents(),
      base::BindOnce(
          &PageContextRequest::ScreenshotReady, base::WrapRefCounted(this),
          std::move(collected.apc->metadata->page_context_sensitive_rects),
          pixel_viewport));
}

void PageContextRequest::ScreenshotReady(std::vector<gfx::RectF> regions,
                                         gfx::Size viewport, SkBitmap bitmap) {
  if (!Validate()) {
    FinishWork();
    return;
  }
  LOG(INFO) << "PAGE tab=" << tab_id_ << " extension=" << extension_->id()
            << " phase=redaction regions=" << regions.size();
  if (!base::ThreadPool::PostTaskAndReplyWithResult(
          FROM_HERE, {base::TaskPriority::USER_VISIBLE},
          base::BindOnce(&EncodePageContextScreenshot, std::move(bitmap),
                        std::move(regions), viewport),
          base::BindOnce(&PageContextRequest::ScreenshotEncoded,
                         base::WrapRefCounted(this)))) {
    Reply(base::unexpected("collection_failed"));
    FinishWork();
  }
}

void PageContextRequest::ScreenshotEncoded(
    base::expected<PageContextScreenshot, std::string> result) {
  base::ScopedClosureRunner done(base::BindOnce(
      &PageContextRequest::FinishWork, base::WrapRefCounted(this)));
  if (response_ && Validate()) {
    if (result.has_value()) {
      api::hwext_page_context::ImageDataResult image;
      image.tab_id = tab_id_;
      image.document_id = document_id_;
      image.captured_at = CapturedAt();
      image.type = api::hwext_page_context::ImageDataType::kScreenshot;
      image.mime_type = "image/png";
      image.data_base64 = std::move(result->data_base64);
      image.width = result->width;
      image.height = result->height;
      Reply(api::hwext_page_context::GetImageData::Results::Create(image));
    } else {
      Reply(base::unexpected(std::move(result.error())));
    }
  }
}

void PageContextRequest::StartPdf() {
#if BUILDFLAG(ENABLE_PDF)
  LOG(INFO) << "PAGE tab=" << tab_id_ << " extension=" << extension_->id()
            << " phase=fetcher kind=pdf";
  auto* helper = pdf::PDFDocumentHelper::MaybeGetForWebContents(web_contents());
  if (!helper || !helper->IsDocumentLoadComplete()) {
    Reply(base::unexpected("unsupported_content"));
    FinishWork();
    return;
  }
  helper->GetPdfBytes(kPdfSizeLimit,
                      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                          base::BindOnce(&PageContextRequest::PdfReady,
                                         base::WrapRefCounted(this)),
                          pdf::mojom::PdfListener::GetPdfBytesStatus::kFailed,
                          std::vector<uint8_t>(), 0u));
#else
  Reply(base::unexpected("unsupported_content"));
  FinishWork();
#endif
}

#if BUILDFLAG(ENABLE_PDF)
void PageContextRequest::PdfReady(
    pdf::mojom::PdfListener::GetPdfBytesStatus status,
    const std::vector<uint8_t>& bytes, uint32_t page_count) {
  base::ScopedClosureRunner done(base::BindOnce(
      &PageContextRequest::FinishWork, base::WrapRefCounted(this)));
  if (!response_ || !Validate()) {
    return;
  }
  if (status != pdf::mojom::PdfListener::GetPdfBytesStatus::kSuccess) {
    Reply(base::unexpected(
        status == pdf::mojom::PdfListener::GetPdfBytesStatus::kSizeLimitExceeded
            ? "size_limit_exceeded"
            : "collection_failed"));
    return;
  }
  // Native saving can fail with empty bytes or grow beyond the input size.
  if (bytes.empty() || bytes.size() > kPdfSizeLimit) {
    Reply(base::unexpected(bytes.empty() ? "collection_failed"
                                         : "size_limit_exceeded"));
    return;
  }
  api::hwext_page_context::ImageDataResult image;
  image.tab_id = tab_id_;
  image.document_id = document_id_;
  image.captured_at = CapturedAt();
  image.type = api::hwext_page_context::ImageDataType::kPdf;
  image.mime_type = "application/pdf";
  image.data_base64 = base::Base64Encode(bytes);
  image.page_count = page_count;
  LOG(INFO) << "PAGE tab=" << tab_id_ << " extension=" << extension_->id()
            << " phase=fetcher status=completed kind=pdf";
  Reply(api::hwext_page_context::GetImageData::Results::Create(image));
}
#endif

void PageContextRequest::Reply(
    base::expected<base::Value::List, std::string> result) {
  if (!response_ || (result.has_value() && !Validate())) {
    return;
  }
  auto keep_alive = base::WrapRefCounted(this);
  timer_.Stop();
  auto response = std::move(response_);
  Observe(nullptr);
  if (!work_pending_) {
    FinishWork();
  }
  LOG(INFO) << "PAGE tab=" << tab_id_ << " extension=" << extension_->id()
            << " phase=response status="
            << (result.has_value() ? "ok" : result.error());
  std::move(response).Run(std::move(result));
}

void PageContextRequest::FinishWork() {
  work_pending_ = false;
  if (response_) {
    return;
  }
  // A timeout ends the response, but the admitted work keeps both quotas until
  // its final callback (including bitmap encoding) has actually completed.
  auto keep_alive = base::WrapRefCounted(this);
  weak_factory_.InvalidateWeakPtrs();
  if (service_) {
    service_->Retire(this);
    service_.reset();
  }
}

void PageContextRequest::Cancel(std::string error) {
  Reply(base::unexpected(std::move(error)));
}

void PageContextRequest::ContextShutdown() {
  context_ = nullptr;
  Cancel("service_unavailable");
}

void PageContextRequest::DidFinishNavigation(content::NavigationHandle* nav) {
  if (nav->HasCommitted() && !nav->IsSameDocument()) {
    Validate();
  }
}

void PageContextRequest::RenderFrameDeleted(content::RenderFrameHost* frame) {
  if (!documents_.empty() &&
      (documents_.front().identity.host == frame->GetGlobalId() ||
       (kind_ == Kind::kContent &&
        std::ranges::any_of(documents_, [&](const auto& doc) {
          return doc.identity.accessible &&
                 doc.identity.host == frame->GetGlobalId();
        })))) {
    Cancel("document_changed");
  }
}

void PageContextRequest::WebContentsDestroyed() {
  Cancel("document_changed");
}

}  // namespace extensions::hwext
