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

if (options_->page_context) {
  auto& rects = page_metadata_->page_context_sensitive_rects;
  const auto& converted = proto_node->content_attributes();
  const bool sensitive =
      mojom_attributes.page_context_sensitive ||
      (converted.has_form_control_data() &&
       ShouldRedactContent(converted.form_control_data()));
  if (sensitive && mojom_attributes.geometry) {
    const auto& geometry = *mojom_attributes.geometry;
    if (geometry.fragment_visible_bounding_boxes.empty()) {
      if (!geometry.visible_bounding_box.IsEmpty()) {
        rects.emplace_back(geometry.visible_bounding_box);
      }
    } else {
      for (const auto& fragment : geometry.fragment_visible_bounding_boxes) {
        rects.emplace_back(fragment);
      }
    }
  }
}
