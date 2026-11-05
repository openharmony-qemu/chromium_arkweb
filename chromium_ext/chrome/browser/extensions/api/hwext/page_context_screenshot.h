// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
// http://www.apache.org/licenses/LICENSE-2.0
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.

#ifndef ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_PAGE_CONTEXT_SCREENSHOT_H_
#define ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_PAGE_CONTEXT_SCREENSHOT_H_

#include <string>
#include <vector>

#include "base/types/expected.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"

namespace extensions {

struct PageContextScreenshot {
  std::string data_base64;
  int width = 0;
  int height = 0;
};

// Run on a worker. Carries no ExtensionFunction/BrowserContext references and
// owns the copied bitmap until all local blur and PNG work has finished.
base::expected<PageContextScreenshot, std::string> EncodePageContextScreenshot(
    SkBitmap bitmap,
    std::vector<gfx::RectF> sensitive_rects,
    gfx::Size apc_viewport_size);

}  // namespace extensions

#endif  // ARKWEB_CHROMIUM_EXT_CHROME_BROWSER_EXTENSIONS_API_HWEXT_PAGE_CONTEXT_SCREENSHOT_H_
