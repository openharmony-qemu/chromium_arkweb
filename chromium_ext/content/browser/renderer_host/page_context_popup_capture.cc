// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0.

#include "arkweb/chromium_ext/content/browser/renderer_host/page_context_popup_capture.h"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/functional/concurrent_callbacks.h"
#include "base/task/single_thread_task_runner.h"
#include "components/viz/common/frame_sinks/copy_output_request.h"
#include "components/viz/host/host_frame_sink_manager.h"
#include "content/browser/compositor/surface_utils.h"
#include "content/browser/renderer_host/render_widget_host_view_base.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkCanvas.h"
#include "ui/compositor/compositor.h"
#include "ui/gfx/geometry/point_conversions.h"

namespace content {
SkBitmap MergePageContextPopup(SkBitmap main,
                              const SkBitmap& popup,
                              const gfx::Vector2d& offset) {
  // A failed popup copy must not turn into a successful picture omitting it.
  if (main.drawsNothing() || popup.drawsNothing()) {
    main.reset();
    return main;
  }
  SkCanvas canvas(main, SkSurfaceProps{});
  canvas.drawImage(popup.asImage(), offset.x(), offset.y());
  return main;
}

namespace {
using CaptureCallback = base::OnceCallback<void(SkBitmap)>;

void CopySurface(RenderWidgetHostView* view, CaptureCallback callback) {
  auto* native = static_cast<RenderWidgetHostViewBase*>(view);
  const viz::SurfaceId surface(native->GetFrameSinkId(),
                              native->GetLocalSurfaceId());
  auto* manager = GetHostFrameSinkManager();
  if (!surface.is_valid() || !manager || !view->IsSurfaceAvailableForCopy()) {
    std::move(callback).Run({});
    return;
  }
  ui::Compositor::ScopedKeepSurfaceAliveCallback keep_alive;
  if (auto* compositor = native->GetCompositor()) {
    keep_alive = compositor->TakeScopedKeepSurfaceAliveCallback(surface);
  }
  auto copy = std::make_unique<viz::CopyOutputRequest>(
      viz::CopyOutputRequest::ResultFormat::RGBA,
      viz::CopyOutputRequest::ResultDestination::kSystemMemory,
      base::BindOnce([](CaptureCallback callback,
                        ui::Compositor::ScopedKeepSurfaceAliveCallback keep_alive,
                        std::unique_ptr<viz::CopyOutputResult> result) {
        if (keep_alive)
          std::move(keep_alive).RunAndReset();
        auto bitmap = result->ScopedAccessSkBitmap();
        std::move(callback).Run(bitmap.GetOutScopedBitmap());
      }, std::move(callback), std::move(keep_alive)));
  copy->set_result_task_runner(base::SingleThreadTaskRunner::GetCurrentDefault());
  manager->RequestCopyOfOutput(surface, std::move(copy));
}
}  // namespace

void CopyPageContextScreenshot(WebContents& contents, CaptureCallback callback) {
  // Keep a background page painting without changing document visibility.
  auto capture_lock = contents.IncrementCapturerCount(
      gfx::Size(), /*stay_hidden=*/true, /*stay_awake=*/false,
      /*is_activity=*/false);
  auto* main = contents.GetRenderWidgetHostView();
  if (!main || main->GetViewBounds().IsEmpty()) {
    capture_lock.RunAndReset();
    std::move(callback).Run({});
    return;
  }
  const gfx::Rect bounds = main->GetViewBounds();
  auto views = contents.GetPopupWidgets();
  std::erase_if(views, [&](auto* view) {
    return !view->IsShowing() || !view->GetViewBounds().Intersects(bounds);
  });
  views.insert(views.begin(), main);
  using Result = std::pair<size_t, SkBitmap>;
  base::ConcurrentCallbacks<Result> copies;
  std::vector<gfx::Vector2d> offsets;
  for (size_t i = 0; i < views.size(); ++i) {
    offsets.push_back(views[i]->GetViewBounds().origin() - bounds.origin());
    CopySurface(views[i], base::BindOnce(
        [](base::OnceCallback<void(Result)> done, size_t index,
           SkBitmap result) {
          std::move(done).Run({index, std::move(result)});
        }, copies.CreateCallback(), i));
  }
  std::move(copies).Done(base::BindOnce(
      [](CaptureCallback callback, base::ScopedClosureRunner capture_lock,
         gfx::Rect bounds,
         std::vector<gfx::Vector2d> offsets, std::vector<Result> results) {
        std::ranges::sort(results, {}, &Result::first);
        auto main = std::move(results.front().second);
        const float scale = float(main.width()) / bounds.width();
        for (size_t i = 1; i < results.size(); ++i) {
          const auto& offset = offsets[results[i].first];
          main = MergePageContextPopup(std::move(main), results[i].second,
              gfx::ToRoundedPoint(gfx::PointF(offset.x() * scale,
                                             offset.y() * scale))
                  .OffsetFromOrigin());
        }
        capture_lock.RunAndReset();
        std::move(callback).Run(std::move(main));
      }, std::move(callback), std::move(capture_lock), bounds,
      std::move(offsets)));
}
}  // namespace content
