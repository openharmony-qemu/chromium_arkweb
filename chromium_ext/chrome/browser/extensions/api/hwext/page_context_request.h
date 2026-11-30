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

#ifndef ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_PAGE_CONTEXT_REQUEST_H_
#define ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_PAGE_CONTEXT_REQUEST_H_

#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted_delete_on_sequence.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "base/types/expected.h"
#include "base/values.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/web_contents_observer.h"
#include "extensions/common/extension.h"
#include "pdf/buildflags.h"
#if BUILDFLAG(ENABLE_PDF)
#include "pdf/mojom/pdf.mojom.h"
#endif
#include "arkweb/chromium_ext/components/optimization_guide/content/browser/page_context_collection.h"
#include "arkweb/chromium_ext/chrome/browser/extensions/api/hwext/page_context_screenshot.h"

namespace extensions::hwext {

class HwextApiService;

class PageContextRequest
    : public base::RefCountedDeleteOnSequence<PageContextRequest>,
      public content::WebContentsObserver {
 public:
  enum class Kind { kContent, kScreenshot, kPdf };
  using Response = base::OnceCallback<void(
      base::expected<base::Value::List, std::string>)>;
  PageContextRequest(base::WeakPtr<HwextApiService> service,
                     content::BrowserContext* context,
                     scoped_refptr<const Extension> extension,
                     content::WebContents& contents, int tab_id, Kind kind,
                     ::hwext::page_context::RequestedFields fields,
                     base::RepeatingCallback<bool()> caller_current,
                     Response response);
  static bool IsTabBusy(content::WebContents& contents);
  static bool CanReadFrame(const Extension& extension, int tab_id,
                            content::RenderFrameHost& frame);
  void Start();
  void Cancel(std::string error);
  void ContextShutdown();
  void CheckAccess();
  const Extension& extension() const { return *extension_; }
  base::WeakPtr<PageContextRequest> GetWeakPtr();

 private:
  friend class PageContextRequestTestPeer;
  friend class base::RefCountedDeleteOnSequence<PageContextRequest>;
  friend class base::DeleteHelper<PageContextRequest>;
  ~PageContextRequest() override;
  // Tests replace only the producer boundary, exercising this actual request's
  // permission, deadline, response and quota ownership code.
  void StartInternal(base::OnceClosure producer_for_testing);
  struct Document {
    ::hwext::page_context::ContentFrame identity;
    content::WeakDocumentPtr weak;
  };
  bool Validate();
  void ContentReady(::hwext::page_context::CollectedPageContext result);
  void Reply(base::expected<base::Value::List, std::string> result);
  void CopyScreenshot();
  void ScreenshotGeometryReady(
      ::hwext::page_context::CollectedPageContext collected);
  void ScreenshotReady(std::vector<gfx::RectF> regions, gfx::Size viewport,
                       SkBitmap bitmap);
  void FinishWork();
  void ScreenshotEncoded(
      base::expected<PageContextScreenshot, std::string> result);
  void StartPdf();
#if BUILDFLAG(ENABLE_PDF)
  void PdfReady(pdf::mojom::PdfListener::GetPdfBytesStatus status,
                const std::vector<uint8_t>& bytes, uint32_t page_count);
#endif
  void DidFinishNavigation(content::NavigationHandle*) override;
  void RenderFrameDeleted(content::RenderFrameHost*) override;
  void WebContentsDestroyed() override;
  base::WeakPtr<HwextApiService> service_;
  raw_ptr<content::BrowserContext> context_;
  scoped_refptr<const Extension> extension_;
  const int tab_id_;
  const Kind kind_;
  const ::hwext::page_context::RequestedFields fields_;
  base::RepeatingCallback<bool()> caller_current_;
  const base::TimeTicks deadline_;
  std::vector<Document> documents_;
  std::string document_id_;
  std::string origin_;
  Response response_;
  bool work_pending_ = false;
  base::OneShotTimer timer_;
  base::WeakPtrFactory<PageContextRequest> weak_factory_{this};
};

}  // namespace extensions::hwext

#endif
