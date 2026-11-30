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

#include "arkweb/chromium_ext/v8/dfx/oom_mojom/v8_oom_reporter_browser_impl.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <map>
#include <sstream>

#include "arkweb/ohos_nweb/src/sysevent/event_reporter.h"
#include "base/json/json_reader.h"
#include "base/logging.h"
#include "base/trace_event/trace_event.h"
#include "base/values.h"
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <fcntl.h>
#include "base/system/sys_info.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "arkweb/build/features/features.h"
#include "arkweb/chromium_ext/v8/dfx/oom_mojom/oom-dump-browser-slots.h"
#include "arkweb/chromium_ext/base/debug/arkweb_dump_info.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "third_party/ohos_ndk/includes/ohos_adapter/ohos_adapter_helper.h"

// ─── OOM heap dump ───

namespace {
constexpr int64_t MAX_MEM_BYTES = 15LL << 30;  // 15GB

// Shared pid validation for both renderer-supplied entry points (dump
// request / OOM report). Format-only: cannot prove the pid is the sender's.
constexpr size_t kMaxPidLen = 10;
bool IsValidRenderPid(const std::string& pid)
{
  // Cast each byte to unsigned char before isdigit: passing a negative int
  // (non-ASCII UTF-8 byte) to isdigit is undefined behaviour.
  return !pid.empty() && pid.size() <= kMaxPidLen && pid != "0" &&
         std::all_of(pid.begin(), pid.end(),
                     [](unsigned char c) { return std::isdigit(c) != 0; });
}

// Input key identifying the arkweb V8 heap dump feature. If appkit does not
// write config data back into eventConfig, the value stays equal to this key
// and is reported as empty (no config data).
constexpr const char* EVENT_CONFIG_KEY = "user.event_config.v8_heap_log_enable";
}  // namespace

void V8OOMReporterImpl::RequestOOMHeapDump(uint32_t render_pid, uint32_t threshold_pct,
                                           RequestOOMHeapDumpCallback reply)
{
  // Renderer-supplied pid: same validation as the OOM-report path.
  if (!IsValidRenderPid(std::to_string(render_pid))) {
    LOG(ERROR) << "OOMDump: invalid render_pid " << render_pid << ", denying";
    std::move(reply).Run(false, mojo::PlatformHandle());
    return;
  }

  // 15GB precheck
  if (base::SysInfo::AmountOfPhysicalMemory().InBytes() >= MAX_MEM_BYTES) {
    LOG(INFO) << "OOMDump: RAM >= 15GB, skip";
    std::move(reply).Run(false, mojo::PlatformHandle());
    return;
  }

  // Decision callback (appkit, injected via the webview bridge):
  // synchronous allow/deny. A real dump request consumes quota. Fail closed:
  // without the callback there is no quota control at all — deny the dump
  // (same semantics as jsvm's DoOomHeapDump when the appkit invoke is absent).
  auto decision = base::debug::GetOOMDumpDecisionCallback();
  if (decision == nullptr) {
    LOG(ERROR) << "OOMDump: no decision callback registered, denying";
    std::move(reply).Run(false, mojo::PlatformHandle());
    return;
  }

  std::string eventConfig = EVENT_CONFIG_KEY;
  bool allowed = decision(static_cast<int32_t>(getpid()), true, eventConfig);
  // If appkit didn't modify eventConfig (still equals the input key), there
  // is no config data to report — store empty instead of the raw key. Stored
  // on this renderer's instance; its own OOM report consumes it later.
  pending_event_config_ = (eventConfig == EVENT_CONFIG_KEY) ? "" : eventConfig;
  if (!allowed) {
    LOG(INFO) << "OOMDump: dump denied (no dump quota)";
    std::move(reply).Run(false, mojo::PlatformHandle());
    return;
  }
  LOG(INFO) << "OOMDump: dump permitted, pct is " << threshold_pct;

  // Output fd callback: get faultloggerd fd (pull mode, per-event).
  auto outputFdCallback = base::debug::GetOutputFdCallback();
  if (outputFdCallback == nullptr) {
    LOG(ERROR) << "OOMDump: no output fd callback registered";
    std::move(reply).Run(false, mojo::PlatformHandle());
    return;
  }
  // The ScopedFD owns the faultloggerd file fd and closes it on every path;
  // crashpad_cb needs it OPEN through its internal fork (the handler child
  // inherits it), so pass .get() — RAII stays armed.
  base::ScopedFD dfx_fd(outputFdCallback(static_cast<int32_t>(render_pid)));
  if (!dfx_fd.is_valid()) {
    LOG(ERROR) << "OOMDump: fd request failed";
    std::move(reply).Run(false, mojo::PlatformHandle());
    return;
  }

  // socketpair + crashpad relay (via GetDumpSnapshotCallback).
  int socks[2] = {-1, -1};
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, socks) != 0) {
    LOG(ERROR) << "OOMDump: socketpair failed";
    std::move(reply).Run(false, mojo::PlatformHandle());
    return;
  }
  base::ScopedFD read_socket(socks[0]);
  base::ScopedFD render_socket(socks[1]);

  // Same as RenderProcessHostOhos::DumpArkWebJSHeap: the crashpad handler is
  // forked+execed below and inherits every browser fd (fd-by-number passing,
  // no close-on-exec sweep). The socket write end must carry FD_CLOEXEC, or
  // the handler keeps a writer copy of the very socket it reads from — EOF
  // never arrives, it blocks in read() forever and never closes the snapshot
  // fd (no file-close notify fires). Mojo transfer is unaffected by CLOEXEC.
  int render_socket_flags = fcntl(render_socket.get(), F_GETFD);
  if (render_socket_flags < 0 ||
      fcntl(render_socket.get(), F_SETFD,
            render_socket_flags | FD_CLOEXEC) < 0) {
    PLOG(ERROR) << "OOMDump: set FD_CLOEXEC on render socket failed";
    std::move(reply).Run(false, mojo::PlatformHandle());
    return;
  }

  auto crashpad_cb = base::debug::GetDumpSnapshotCallback();
  if (crashpad_cb == nullptr) {
    LOG(ERROR) << "OOMDump: no crashpad callback, denying";
    std::move(reply).Run(false, mojo::PlatformHandle());
    return;
  }
  crashpad_cb(static_cast<int>(render_pid), dfx_fd.get(), read_socket.get());

  // Reply with render-side socket fd; dfx_fd closes at scope exit.
  std::move(reply).Run(true, mojo::PlatformHandle(std::move(render_socket)));
}

void V8OOMReporterImpl::ProcessPendingReceiver(mojo::PendingReceiver<v8_oom::mojom::V8OOMReporter>& receiver)
{
  mojo::MakeSelfOwnedReceiver(std::make_unique<V8OOMReporterImpl>(), std::move(receiver));
}

namespace {

// Hardening limits for renderer-supplied OOM telemetry (see security review):
// the whole payload is untrusted input from a possibly-compromised renderer.
constexpr size_t kMaxOomJsonSize = 8 * 1024;
constexpr size_t kMaxFieldLen = 256;
std::atomic<int> g_rejectedCount{0};

// Truncate to a UTF-8 code point boundary so no multi-byte character is split.
std::string TruncateUtf8(const std::string& s, size_t maxBytes = kMaxFieldLen) {
  if (s.size() <= maxBytes) {
    return s;
  }
  size_t cut = maxBytes;
  while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) {
    --cut;  // back off to the start of the multi-byte sequence
  }
  return s.substr(0, cut) + "...(truncated)";
}

}  // namespace

static void ReportV8OOMTraceNLog(std::map<std::string, std::string>& oomMap)
{
  std::ostringstream logStream;
  logStream << "type = " << TruncateUtf8(oomMap["type"]) << ", "
            << "pid = " << TruncateUtf8(oomMap["pid"]) << ", "
            << "rss = " << TruncateUtf8(oomMap["rss"]) << "KB, "
            << "pss = " << TruncateUtf8(oomMap["pss"]) << "KB, "
            << "fd_num = " << TruncateUtf8(oomMap["fd_num"]) << ", "
            << "js_heap_total = " << TruncateUtf8(oomMap["js_heap_total"])
            << "KB, "
            << "js_heap_used = " << TruncateUtf8(oomMap["js_heap_used"])
            << "KB, "
            << "url = " << TruncateUtf8(oomMap["url"]) << ", "
            << "oom_location = " << TruncateUtf8(oomMap["oom_location"]) << ", "
            << "oom_detail = " << TruncateUtf8(oomMap["oom_detail"]) << ", "
            << "event_config = " << TruncateUtf8(oomMap["event_config"]);
  std::string logMsg = logStream.str();

  TRACE_EVENT1("base", "WEBVIEW::V8_JS_MEM_LEAK", "V8_OOM_INFO", logMsg);
  LOG(INFO) << logMsg;
}

static void ReportV8OOMInfo(const std::string& oomInfoJson, const std::string& eventConfig)
{
  // Untrusted input: cap the payload size before parsing (parse cost stays off
  // the growth path of a hostile renderer).
  if (oomInfoJson.size() > kMaxOomJsonSize) {
    LOG(ERROR) << "oomInfoJson too large (" << oomInfoJson.size() << " > "
               << kMaxOomJsonSize << "), rejected #" << ++g_rejectedCount;
    return;
  }

  const auto oomInfo = base::JSONReader::ReadAndReturnValueWithError(
      oomInfoJson, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  if (!oomInfo.has_value()) {
    LOG(ERROR) << "get oomInfo error:" << oomInfo.error().message;
    return;
  }

  if (!oomInfo->is_dict()) {
    LOG(ERROR) << "oomInfo is not a dictionary type";
    return;
  }

  const base::Value::Dict& oomInfoDict = oomInfo->GetDict();
  const auto extractString = [&](const std::string& key, const std::string& defaultValue) {
    return oomInfoDict.FindString(key) ? *oomInfoDict.FindString(key) : defaultValue;
  };

  std::string pid = extractString("pid", "0");
  if (!IsValidRenderPid(pid)) {
    LOG(ERROR) << "process pid is invalid";
    return;
  }

  std::map<std::string, std::string> oomMap = {
    {"type", extractString("type", "")},
    {"pid", pid},
    {"rss", extractString("rss", "0")},
    {"pss", extractString("pss", "0")},
    {"fd_num", extractString("fd_num", "0")},
    {"js_heap_total", extractString("js_heap_total", "0")},
    {"js_heap_used", extractString("js_heap_used", "0")},
    {"url", extractString("url", "")},
    {"oom_location", extractString("oom_location", "")},
    {"oom_detail", extractString("oom_detail", "")},
    {"event_config", eventConfig}
  };

  ReportV8OOMTraceNLog(oomMap);

#if !defined(COMPONENT_BUILD)
  // TID = render pid (oomMap["pid"]); PID (browser pid) filled inside ReportRendererMem.
  ReportRendererMem(oomMap["type"], oomMap["pid"], oomMap["rss"], oomMap["pss"],
                    oomMap["js_heap_total"], oomMap["js_heap_used"], "0", oomMap["url"],
                    oomMap["event_config"]);
#endif
}

void V8OOMReporterImpl::ReportV8OOM(const std::string& eventName, const std::string& oomInfoJson)
{
  if (eventName == V8OOMReporterImpl::V8_JS_MEM_LEAK) {
    // Take this renderer's eventConfig (stored by its dump request) and hand
    // it to the report — empty when no dump was requested before this OOM.
    std::string eventConfig = std::move(pending_event_config_);
    pending_event_config_.clear();
    ReportV8OOMInfo(oomInfoJson, eventConfig);
  }
}
