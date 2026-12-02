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

// Fuzzes the params parse layer shared by the three AI page DOM capture paths
// (BuildFullDomResult / BuildLiteDomResult / BuildExtractorDomResult).
//
// `params` is the only untrusted input those paths share: it arrives from the
// browser process as a raw mojo string (cef.mojom GetFullDom / GetLiteDom /
// GetExtractorDom) and is parsed before any Blink object is touched. Driving
// the parsers directly keeps the fuzzer free of a WebLocalFrame harness.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "base/check_op.h"
#include "base/debug/alias.h"
#include "base/values.h"
#include "build/build_config.h"
#include "ui/gfx/geometry/rect_f.h"

#if BUILDFLAG(IS_OHOS)
namespace arkweb::ai_page::internal {

// Implemented in ai_page_dom_collector.cc. Declared here the same way
// ai_page_dom_collector_unittest.cc declares them, so the fuzzer can reach the
// internal parsers without adding a production header entry.
struct ExtractorParams {
  bool aceFormat = false;
  double offsetX = 0.0;
  double offsetY = 0.0;
  std::optional<gfx::RectF> queryRect;
  std::optional<double> pointX;
  std::optional<double> pointY;
};

base::Value::Dict ParseParams(const std::string& params);
ExtractorParams ParseExtractorParams(const std::string& params);

}  // namespace arkweb::ai_page::internal

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (data == nullptr) {
    return 0;
  }

  std::string params(reinterpret_cast<const char*>(data), size);

  // Malformed JSON must degrade to an empty dict, never crash.
  base::Value::Dict parsed = arkweb::ai_page::internal::ParseParams(params);
  size_t parsed_size = parsed.size();
  base::debug::Alias(&parsed_size);

  arkweb::ai_page::internal::ExtractorParams extractor =
      arkweb::ai_page::internal::ParseExtractorParams(params);
  base::debug::Alias(&extractor.aceFormat);
  base::debug::Alias(&extractor.offsetX);
  base::debug::Alias(&extractor.offsetY);

  // queryRect is only built when the raw width and height are both strictly
  // positive as doubles. RectF stores them as float, so sub-1e-45 inputs narrow
  // to 0. Assert the parser-level invariant on the double values rather than on
  // the narrowed float, otherwise those inputs look like a broken invariant.
  if (extractor.queryRect.has_value()) {
    std::optional<double> rawWidth = parsed.FindDouble("width");
    std::optional<double> rawHeight = parsed.FindDouble("height");
    CHECK(rawWidth && *rawWidth > 0);
    CHECK(rawHeight && *rawHeight > 0);
  }

  // Offsets are only assigned when outputFormat is "ace" (see
  // ParseExtractorParams). For any other format they stay at the struct default
  // and are never read, so there is no invariant worth a CHECK here: the
  // assertion would be a tautology on today's code and would turn a future
  // harmless refactor into a fuzz crash. The values are already kept alive by
  // the base::debug::Alias calls above.

  return 0;
}
#endif  // BUILDFLAG(IS_OHOS)
