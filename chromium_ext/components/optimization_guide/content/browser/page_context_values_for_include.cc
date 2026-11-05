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

#ifndef COMPONENTS_OPTIMIZATION_GUIDE_CONTENT_BROWSER_PAGE_CONTENT_PROTO_UTIL_H_
#error "Include only in Converter::ConvertNode or ConvertPopupNode."
#endif

if (options_->page_context && mojom_attributes.page_context_value &&
    mojom_attributes.dom_node_id) {
  if (auto source = get_render_frame_info_.Run(
          source_frame_token.child_id, source_frame_token.frame_token)) {
    auto& values =
        page_metadata_->page_context_values[source->serialized_server_token];
    values[*mojom_attributes.dom_node_id] = *mojom_attributes.page_context_value;
  }
}

#include "arkweb/chromium_ext/components/optimization_guide/content/browser/page_context_sensitive_rects_for_include.cc"
