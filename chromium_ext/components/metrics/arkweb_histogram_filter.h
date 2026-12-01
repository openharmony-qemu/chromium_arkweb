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

#ifndef COMPONENTS_METRICS_ARKWEB_HISTOGRAM_FILTER_H_
#define COMPONENTS_METRICS_ARKWEB_HISTOGRAM_FILTER_H_

#include <string_view>

#include "base/memory/raw_ptr.h"
#include "base/metrics/histogram_snapshot_manager.h"

namespace metrics {

class MetricsLog;

class ArkWebHistogramFilter : public base::HistogramSnapshotManager {
 public:
  explicit ArkWebHistogramFilter(MetricsLog* log);

  ArkWebHistogramFilter(const ArkWebHistogramFilter&) = delete;
  ArkWebHistogramFilter& operator=(const ArkWebHistogramFilter&) = delete;

  ~ArkWebHistogramFilter() override = default;

  // base::HistogramSnapshotManager:
  void RecordDelta(const base::HistogramBase& histogram,
                   const base::HistogramSamples& snapshot) override;

 private:
  bool IsUseCounterHistogram(const std::string_view& name) const;
  
  static const char* const kUseCounterPrefixes[];
  const raw_ptr<MetricsLog> log_;
};
} // namespace metrics
#endif // COMPONENTS_METRICS_ARKWEB_HISTOGRAM_FILTER_H_