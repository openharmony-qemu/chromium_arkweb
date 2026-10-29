/*
 * Copyright (c) 2025-2025 Huawei Device Co., Ltd.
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

#if BUILDFLAG(ARKWEB_EX_FALLBACK_PROXY)
#include "base/base_switches.h"
#include "base/command_line.h"
#include "arkweb/chromium_ext/content/public/common/content_switches_ext.h"
#endif

#if BUILDFLAG(ENABLE_ARKWEB_EXT) && BUILDFLAG(IS_ARKWEB)
#include "base/command_line.h"
#include "base/json/json_writer.h"
#include "base/values.h"
#include "arkweb/chromium_ext/base/arkweb_report_statistics.h"
#include "arkweb/chromium_ext/content/public/common/content_switches_ext.h"
#include "arkweb/chromium_ext/url/ohos/log_utils.h"
#include "net/cert/x509_certificate.h"
#endif

#if BUILDFLAG(ARKWEB_EXT_NAVIGATION)
#include "base/uuid.h"
#endif

namespace net {

#if BUILDFLAG(ARKWEB_EX_FALLBACK_PROXY)
ProxyDelegate* URLRequest::proxy_delegate() const {
  return context_->proxy_delegate();
}

void URLRequest::HandleFallbackProxyResult() {
  if (!response_info_.used_fallback_proxy) {
    return;
  }

  if (!proxy_delegate()) {
    return;
  }

  LOG(DEBUG) << "Handle fallback proxy result, error_code " << status_
             << ", fallback_proxy_error_code " << fallback_proxy_error_code_
             << ", url " << url::LogUtils::ConvertUrlWithMask(url().spec());
  if (fallback_proxy_error_code_ == OK &&
      isolation_info().request_type() ==
          IsolationInfo::RequestType::kMainFrame) {
    proxy_delegate()->AddSuccessMainFrameHosts(url().GetHost());
  }
}
#endif  // BUILDFLAG(ARKWEB_EX_FALLBACK_PROXY)

#if BUILDFLAG(ENABLE_ARKWEB_EXT) && BUILDFLAG(IS_ARKWEB)
void URLRequest::ReportSslCancelWithErrorNotReached(int error,
                                                    const SSLInfo& ssl_info) {
  if (!base::CommandLine::ForCurrentProcess()->HasSwitch(
          ::switches::kEnableNwebEx)) {
    return;
  }
  base::Value::Dict record;
  record.Set("url", url::LogUtils::ConvertUrl(url().spec(), true));
  record.Set("error", error);
  record.Set("is_pending", is_pending_);
  record.Set("has_job", job_.get() != nullptr);
  record.Set("job_has_response_started",
             job_.get() && job_->has_response_started());
  record.Set("calling_delegate", calling_delegate_);
  record.Set("has_notified_completion", has_notified_completion_);
  record.Set("cert_status", static_cast<int>(ssl_info.cert_status));
  if (ssl_info.cert) {
    record.Set("cert_issuer", ssl_info.cert->issuer().GetDisplayName());
  }
  if (ssl_info.unverified_cert) {
    record.Set("unverified_cert_issuer",
               ssl_info.unverified_cert->issuer().GetDisplayName());
  }
  auto json = base::WriteJson(record);
  if (json) {
    LOG(ERROR) << __func__ << " message:" << json.value();
    base::ohos::OperationStatistics::Statistics(
        base::ohos::REGION_CHINA, base::ohos::PLATFORM_OPERATION_ANALYSIS,
        base::ohos::OperationStatistics::GROUP_BECE,
        "ssl_cancel_with_error_notreached",
        base::ohos::OperationStatistics::DEFAULT_DATA_VERSION, json.value(),
        true, false, true, base::ohos::REPORT_IMMEDIATELY);
  }
}
#endif  // BUILDFLAG(ENABLE_ARKWEB_EXT) && BUILDFLAG(IS_ARKWEB)

#if BUILDFLAG(ARKWEB_EXT_NAVIGATION)
int URLRequest::GetOriginalNetErrorCode() const {
  if (job_) {
    return job_->GetOriginalNetErrorCode();
  }
  return 0;
}

ConnectionAttempts URLRequest::GetExtraConnectionAttempts() const {
  if (job_) {
    return job_->GetExtraConnectionAttempts();
  }
  return {};
}

std::vector<net::RequestAttempt> URLRequest::GetRequestAttempts() const {
  if (job_) {
    return job_->GetRequestAttempts();
  }
  return {};
}

#endif  // BUILDFLAG(ARKWEB_EXT_NAVIGATION)

}  // namespace net
