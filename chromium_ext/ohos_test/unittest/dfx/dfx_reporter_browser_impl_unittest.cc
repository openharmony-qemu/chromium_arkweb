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

#include <gtest/gtest.h>

#include <map>
#include <sstream>
#include <vector>

#include "arkweb/chromium_ext/content/common/dfx/mojom/dfx_reporting.mojom.h"
#include "arkweb/ohos_nweb/src/sysevent/event_reporter.h"
#include "base/json/json_reader.h"
#include "base/logging.h"
#include "base/memory/weak_ptr.h"
#include "base/synchronization/lock.h"
#include "base/test/task_environment.h"
#include "base/trace_event/trace_event.h"
#include "base/values.h"
#include "content/public/browser/gpu_data_manager.h"
#include "content/public/test/browser_task_environment.h"
#include "gpu/ipc/common/memory_stats.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"

#define private public
#include "arkweb/chromium_ext/content/browser/dfx/dfx_reporter_browser_impl.h"
#undef private

class DfxReporterBrowserImplTest : public testing::Test {
 public:
  // Several reporters transitively reach GpuDataManager /
  // GpuProcessHost::CallOnUI, which resolve task runners through
  // BrowserTaskExecutor. A fixture-scoped environment keeps the browser
  // threads alive for the whole suite; per-test environments would let the
  // GpuDataManagerImpl singleton outlive torn-down task runners.
  content::BrowserTaskEnvironment task_environment_;

  void SetUp() {}
  void TearDown() {}
};

TEST_F(DfxReporterBrowserImplTest, OnVideoMemoryUsageStatsUpdate) {
  pid_t pid = 1234;
  bool isSysEvent = false;
  std::map<std::string, std::string> memMap0;
  memMap0["type"] = "unknown";
  memMap0["pid"] = "1234";
  memMap0["rss"] = "unknown";
  memMap0["fd_num"] = "unknown";
  memMap0["js_heap_total"] = "unknown";
  memMap0["js_heap_used"] = "unknown";
  memMap0["gpu_mem"] = "unknown";
  const std::map<std::string, std::string> memMap = memMap0;
  gpu::VideoMemoryUsageStats gpu_memory_stats;
  if (!gpu_memory_stats.process_map.empty()) {
    gpu_memory_stats.process_map.clear();
  }
  testing::internal::CaptureStderr();
  OnVideoMemoryUsageStatsUpdate(pid, memMap, isSysEvent, gpu_memory_stats);
  std::string log_output = testing::internal::GetCapturedStderr();
  EXPECT_NE(log_output.find("gpu_mem = unknown"), std::string::npos);
  log_output = "";

  gpu::VideoMemoryUsageStats::ProcessStats stats;
  isSysEvent = true;
  stats.has_duplicates = true;
  stats.video_memory = 2048;
  gpu_memory_stats.process_map[1] = stats;
  testing::internal::CaptureStderr();
  OnVideoMemoryUsageStatsUpdate(pid, memMap, isSysEvent, gpu_memory_stats);
  log_output = testing::internal::GetCapturedStderr();
  EXPECT_NE(log_output.find("gpu_mem = 0"), std::string::npos);
  log_output = "";

  gpu_memory_stats.process_map[1234] = stats;
  testing::internal::CaptureStderr();
  OnVideoMemoryUsageStatsUpdate(pid, memMap, isSysEvent, gpu_memory_stats);
  log_output = testing::internal::GetCapturedStderr();
  EXPECT_NE(log_output.find("gpu_mem = 2"), std::string::npos);
}

TEST_F(DfxReporterBrowserImplTest, ReportRendererInfo001) {
  const std::string sysEventInfoJson = "";
  ReportRendererInfo(sysEventInfoJson, false);
  ReportRendererInfo(sysEventInfoJson, true);
}

TEST_F(DfxReporterBrowserImplTest, ReportRendererInfo002) {
  const std::string sysEventInfoJson = "invalid json string";
  ReportRendererInfo(sysEventInfoJson, false);
  ReportRendererInfo(sysEventInfoJson, true);
}

TEST_F(DfxReporterBrowserImplTest, ReportRendererInfo003) {
  const std::string sysEventInfoJson =
      R"({
        "fd_num":"43690",
        "js_heap_total":"12297829382473034410",
        "js_heap_used":"12297829382473034410",
        "pid":"-1431655766",
        "pss":"12297829382473034410",
        "rss":"12297829382473034410",
        "type":"gpu",
        "url":""
    })";
  ReportRendererInfo(sysEventInfoJson, false);
  ReportRendererInfo(sysEventInfoJson, true);
}

TEST_F(DfxReporterBrowserImplTest, ReportRendererInfo004) {
  const std::string sysEventInfoJson =
      R"({
        "fd_num":"43690",
        "js_heap_total":"12297829382473034410",
        "js_heap_used":"12297829382473034410",
        "pid":"0",
        "pss":"12297829382473034410",
        "rss":"12297829382473034410",
        "type":"gpu",
        "url":""
    })";
  ReportRendererInfo(sysEventInfoJson, false);
  ReportRendererInfo(sysEventInfoJson, true);
}

TEST_F(DfxReporterBrowserImplTest, ReportHiSysEvent) {
  DfxReporterImpl dfxreporterimpl;
  dfxreporterimpl.ReportHiSysEvent("test_eventname", "");
  dfxreporterimpl.ReportHiSysEvent("PAGE_MEM_LEAK", "");
}

TEST_F(DfxReporterBrowserImplTest, ReportHiSysEvent_BasicRenderMem) {
  DfxReporterImpl dfxreporterimpl;
  dfxreporterimpl.ReportHiSysEvent("BASIC_RENDER_MEM", "");
}

TEST_F(DfxReporterBrowserImplTest,
       ReportHiSysEvent_BasicRenderMem_InvalidJson) {
  DfxReporterImpl dfxreporterimpl;
  dfxreporterimpl.ReportHiSysEvent("BASIC_RENDER_MEM", "invalid json");
}

TEST_F(DfxReporterBrowserImplTest, ReportHiSysEvent_BasicRenderMem_ValidJson) {
  DfxReporterImpl dfxreporterimpl;
  const std::string sysEventInfoJson =
      R"({
        "pid":"1234",
        "rss":"1024",
        "pss":"2048",
        "swap_pss":"512",
        "fd_num":"100",
        "oom_score_adj":"1000",
        "js_heap_total":"4096",
        "js_heap_used":"2048",
        "pa":"8192"
    })";
  dfxreporterimpl.ReportHiSysEvent("BASIC_RENDER_MEM", sysEventInfoJson);
}

TEST_F(DfxReporterBrowserImplTest, OnRenderMemReport) {
  DfxReporterImpl dfxreporterimpl;
  pid_t pid = 1234;
  std::map<std::string, std::string> memMap;
  memMap["pid"] = "1234";
  memMap["rss"] = "1024";
  memMap["pss"] = "2048";
  memMap["swap_pss"] = "512";
  memMap["fd_num"] = "100";
  memMap["oom_score_adj"] = "1000";
  memMap["js_heap_total"] = "4096";
  memMap["js_heap_used"] = "2048";
  memMap["pa"] = "8192";

  gpu::VideoMemoryUsageStats gpu_memory_stats;
  gpu_memory_stats.process_map.clear();

  testing::internal::CaptureStderr();
  dfxreporterimpl.OnRenderMemReport(pid, memMap, gpu_memory_stats);
  std::string log_output = testing::internal::GetCapturedStderr();
}

TEST_F(DfxReporterBrowserImplTest, OnRenderMemReport_WithGpuMemory) {
  DfxReporterImpl dfxreporterimpl;
  pid_t pid = 1234;
  std::map<std::string, std::string> memMap;
  memMap["pid"] = "1234";
  memMap["rss"] = "1024";
  memMap["pss"] = "2048";
  memMap["swap_pss"] = "512";
  memMap["fd_num"] = "100";
  memMap["oom_score_adj"] = "1000";
  memMap["js_heap_total"] = "4096";
  memMap["js_heap_used"] = "2048";
  memMap["pa"] = "8192";

  gpu::VideoMemoryUsageStats gpu_memory_stats;
  gpu::VideoMemoryUsageStats::ProcessStats stats;
  stats.video_memory = 2048 * 1024;
  gpu_memory_stats.process_map[pid] = stats;

  testing::internal::CaptureStderr();
  dfxreporterimpl.OnRenderMemReport(pid, memMap, gpu_memory_stats);
  std::string log_output = testing::internal::GetCapturedStderr();
}

TEST_F(DfxReporterBrowserImplTest, OnRenderMemReport_GpuMemoryNotFound) {
  DfxReporterImpl dfxreporterimpl;
  pid_t pid = 1234;
  std::map<std::string, std::string> memMap;
  memMap["pid"] = "1234";
  memMap["rss"] = "1024";

  gpu::VideoMemoryUsageStats gpu_memory_stats;
  gpu::VideoMemoryUsageStats::ProcessStats stats;
  stats.video_memory = 2048 * 1024;
  gpu_memory_stats.process_map[5678] = stats;

  testing::internal::CaptureStderr();
  dfxreporterimpl.OnRenderMemReport(pid, memMap, gpu_memory_stats);
  std::string log_output = testing::internal::GetCapturedStderr();
}

TEST_F(DfxReporterBrowserImplTest, CollectBasicBrowserMem) {
  DfxReporterImpl dfxreporterimpl;
  testing::internal::CaptureStderr();
  dfxreporterimpl.CollectBasicBrowserMem();
  std::string log_output = testing::internal::GetCapturedStderr();
}

TEST_F(DfxReporterBrowserImplTest, CollectGpuMemory) {
  DfxReporterImpl dfxreporterimpl;
  pid_t pid = 1234;
  std::map<std::string, std::string> memMap;
  memMap["pid"] = "1234";
  memMap["rss"] = "1024";

  testing::internal::CaptureStderr();
  dfxreporterimpl.CollectGpuMemory(pid, memMap);
  std::string log_output = testing::internal::GetCapturedStderr();
}

TEST_F(DfxReporterBrowserImplTest, CollectBasicRenderMem) {
  DfxReporterImpl dfxreporterimpl;
  const std::string sysEventInfoJson =
      R"({
        "pid":"1234",
        "rss":"1024",
        "pss":"2048",
        "swap_pss":"512",
        "fd_num":"100",
        "oom_score_adj":"1000",
        "js_heap_total":"4096",
        "js_heap_used":"2048",
        "pa":"8192"
    })";

  testing::internal::CaptureStderr();
  dfxreporterimpl.CollectBasicRenderMem(sysEventInfoJson);
  std::string log_output = testing::internal::GetCapturedStderr();
}

TEST_F(DfxReporterBrowserImplTest, CollectBasicRenderMem_InvalidPid) {
  DfxReporterImpl dfxreporterimpl;
  const std::string sysEventInfoJson =
      R"({
        "pid":"invalid",
        "rss":"1024"
    })";

  testing::internal::CaptureStderr();
  dfxreporterimpl.CollectBasicRenderMem(sysEventInfoJson);
  std::string log_output = testing::internal::GetCapturedStderr();
  EXPECT_NE(log_output.find("render process pid is invalid"),
            std::string::npos);
}

TEST_F(DfxReporterBrowserImplTest, CollectBasicRenderMem_ZeroPid) {
  DfxReporterImpl dfxreporterimpl;
  const std::string sysEventInfoJson =
      R"({
        "pid":"0",
        "rss":"1024"
    })";

  testing::internal::CaptureStderr();
  dfxreporterimpl.CollectBasicRenderMem(sysEventInfoJson);
  std::string log_output = testing::internal::GetCapturedStderr();
  EXPECT_NE(log_output.find("render process pid is invalid"),
            std::string::npos);
}

TEST_F(DfxReporterBrowserImplTest, CollectBasicRenderMem_MissingFields) {
  DfxReporterImpl dfxreporterimpl;
  const std::string sysEventInfoJson =
      R"({
        "pid":"1234"
    })";

  testing::internal::CaptureStderr();
  dfxreporterimpl.CollectBasicRenderMem(sysEventInfoJson);
  std::string log_output = testing::internal::GetCapturedStderr();
}

TEST_F(DfxReporterBrowserImplTest, ReportRendererInfo_ValidPid) {
  const std::string sysEventInfoJson =
      R"({
        "fd_num":"100",
        "js_heap_total":"4096",
        "js_heap_used":"2048",
        "pid":"1234",
        "pss":"2048",
        "rss":"1024",
        "type":"gpu",
        "url":"https://example.com"
    })";
  // Valid pid reaches GetGpuUsage; without a gpu process,
  // GpuProcessHost::CallOnUI is a no-op and no report is issued.
  ReportRendererInfo(sysEventInfoJson, false);
  ReportRendererInfo(sysEventInfoJson, true);
}

TEST_F(DfxReporterBrowserImplTest, ReportMemInfo_WrapsReportRendererInfo) {
  DfxReporterImpl dfxreporterimpl;
  testing::internal::CaptureStderr();
  dfxreporterimpl.ReportMemInfo("invalid json");
  EXPECT_NE(
      testing::internal::GetCapturedStderr().find("get sysEventInfo error"),
      std::string::npos);
  // Valid pid path (previously uncovered).
  const std::string sysEventInfoJson = R"({"pid":"1234","rss":"1024"})";
  dfxreporterimpl.ReportMemInfo(sysEventInfoJson);
}

TEST_F(DfxReporterBrowserImplTest, ReportHiSysEvent_PayloadTooLarge) {
  DfxReporterImpl dfxreporterimpl;
  // 64KB + 1 bytes must be rejected by the DoS guard for both plain and
  // raw-json registered events.
  const std::string oversized(64 * 1024 + 1, 'a');
  testing::internal::CaptureStderr();
  dfxreporterimpl.ReportHiSysEvent("PICTURE_DECODE", oversized);
  EXPECT_NE(
      testing::internal::GetCapturedStderr().find("hiSysEvent JSON too large"),
      std::string::npos);

  testing::internal::CaptureStderr();
  dfxreporterimpl.ReportHiSysEvent(DfxReporterImpl::PAGE_MEM_LEAK, oversized);
  EXPECT_NE(
      testing::internal::GetCapturedStderr().find("hiSysEvent JSON too large"),
      std::string::npos);
}

TEST_F(DfxReporterBrowserImplTest, ReportHiSysEvent_InvalidJson) {
  DfxReporterImpl dfxreporterimpl;
  testing::internal::CaptureStderr();
  dfxreporterimpl.ReportHiSysEvent("PICTURE_DECODE", "not json");
  EXPECT_NE(
      testing::internal::GetCapturedStderr().find("Invalid JSON for event"),
      std::string::npos);

  // Non-dict JSON is rejected by the same guard.
  dfxreporterimpl.ReportHiSysEvent("PICTURE_DECODE", "[1,2,3]");
}

TEST_F(DfxReporterBrowserImplTest, ReportHiSysEvent_VideoEncodeFormat) {
  DfxReporterImpl dfxreporterimpl;
  testing::internal::CaptureStderr();
  dfxreporterimpl.ReportHiSysEvent("VIDEO_ENCODE_FORMAT", "{}");
  EXPECT_NE(testing::internal::GetCapturedStderr().find(
                "VIDEO_ENCODE_FORMAT missing encode_format"),
            std::string::npos);

  // Valid payload dispatches to ReportVideoEncodeFormat.
  dfxreporterimpl.ReportHiSysEvent("VIDEO_ENCODE_FORMAT",
                                   R"({"encode_format":"H264"})");
}

TEST_F(DfxReporterBrowserImplTest, ReportHiSysEvent_PictureDecode) {
  DfxReporterImpl dfxreporterimpl;
  testing::internal::CaptureStderr();
  dfxreporterimpl.ReportHiSysEvent("PICTURE_DECODE", "{}");
  EXPECT_NE(testing::internal::GetCapturedStderr().find(
                "PICTURE_DECODE missing picture_type"),
            std::string::npos);

  // Valid payload dispatches to ReportPictureDecode.
  dfxreporterimpl.ReportHiSysEvent("PICTURE_DECODE",
                                   R"({"picture_type":"image/jpeg"})");
}

TEST_F(DfxReporterBrowserImplTest, ReportHiSysEvent_FfmpegCodecOperation) {
  DfxReporterImpl dfxreporterimpl;
  testing::internal::CaptureStderr();
  dfxreporterimpl.ReportHiSysEvent("FFMPEG_CODEC_OPERATION",
                                   R"({"codec_type":"video"})");
  EXPECT_NE(testing::internal::GetCapturedStderr().find(
                "FFMPEG_CODEC_OPERATION missing fields"),
            std::string::npos);

  // Valid payload dispatches to ReportFfmpegCodecOperation.
  dfxreporterimpl.ReportHiSysEvent("FFMPEG_CODEC_OPERATION",
                                   R"({"codec_type":"video","format":"mp4"})");
}

TEST_F(DfxReporterBrowserImplTest, ReportHiSysEvent_DuplicateFileUpload) {
  DfxReporterImpl dfxreporterimpl;
  testing::internal::CaptureStderr();
  dfxreporterimpl.ReportHiSysEvent("DUPLICATE_FILE_UPLOAD", "{}");
  EXPECT_NE(testing::internal::GetCapturedStderr().find(
                "DUPLICATE_FILE_UPLOAD missing error_desc"),
            std::string::npos);

  // Valid payload dispatches to ReportDuplicateFileUpload.
  dfxreporterimpl.ReportHiSysEvent("DUPLICATE_FILE_UPLOAD",
                                   R"({"error_desc":"duplicated"})");
}

TEST_F(DfxReporterBrowserImplTest, ReportHiSysEvent_BlankScreenEvent) {
  DfxReporterImpl dfxreporterimpl;
  // Missing "count".
  testing::internal::CaptureStderr();
  dfxreporterimpl.ReportHiSysEvent("ARKWEB_BLANK_SCREEN_EVENT",
                                   R"({"reason":0})");
  EXPECT_NE(testing::internal::GetCapturedStderr().find("missing fields"),
            std::string::npos);

  // Invalid range: count < 0.
  dfxreporterimpl.ReportHiSysEvent("ARKWEB_BLANK_SCREEN_EVENT",
                                   R"({"reason":0,"count":-1})");

  // Valid payload dispatches to ReportBlankScreen.
  dfxreporterimpl.ReportHiSysEvent("ARKWEB_BLANK_SCREEN_EVENT",
                                   R"({"reason":1,"count":2})");
}

TEST_F(DfxReporterBrowserImplTest, ReportHiSysEvent_WebMediaPlayError) {
  DfxReporterImpl dfxreporterimpl;
  testing::internal::CaptureStderr();
  dfxreporterimpl.ReportHiSysEvent(
      "WEB_MEDIA_PLAY_ERROR", R"({"error_type":"audio","error_code":404})");
  EXPECT_NE(testing::internal::GetCapturedStderr().find(
                "WEB_MEDIA_PLAY_ERROR missing fields"),
            std::string::npos);

  // Invalid range: error_code > 100000.
  dfxreporterimpl.ReportHiSysEvent(
      "WEB_MEDIA_PLAY_ERROR",
      R"({"error_type":"audio","error_code":100001,"error_desc":"failed"})");

  // Valid payload dispatches to ReportWebMediaPlayErrorInfo.
  dfxreporterimpl.ReportHiSysEvent(
      "WEB_MEDIA_PLAY_ERROR",
      R"({"error_type":"audio","error_code":404,"error_desc":"failed"})");
}

TEST_F(DfxReporterBrowserImplTest, FreezeReporter_ReportRenderFreeze) {
  FreezeReporterImpl freezereporterimpl;
  testing::internal::CaptureStderr();
  freezereporterimpl.ReportRenderFreeze(1234, "test_process", "freeze_msg",
                                        1000);
}

TEST_F(DfxReporterBrowserImplTest, ProcessPendingReceiver) {
  // Task runner plumbing comes from the fixture BrowserTaskEnvironment.

  // DfxReporterImpl self-owned receiver wiring.
  mojo::PendingRemote<dfx::mojom::DfxReporter> pending_remote;
  auto receiver = pending_remote.InitWithNewPipeAndPassReceiver();
  DfxReporterImpl::ProcessPendingReceiver(receiver);
  EXPECT_FALSE(receiver.is_valid());

  // FreezeReporterImpl self-owned receiver wiring.
  mojo::PendingRemote<dfx::mojom::FreezeReporter> pending_remote2;
  auto receiver2 = pending_remote2.InitWithNewPipeAndPassReceiver();
  FreezeReporterImpl::ProcessPendingReceiver(std::move(receiver2));
}
