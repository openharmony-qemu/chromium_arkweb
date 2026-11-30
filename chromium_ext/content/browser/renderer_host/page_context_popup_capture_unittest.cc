// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0.

#include "arkweb/chromium_ext/content/browser/renderer_host/page_context_popup_capture.h"

#include <utility>

#include "base/run_loop.h"
#include "base/test/bind.h"
#include "components/viz/common/surfaces/parent_local_surface_id_allocator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/test_renderer_host.h"
#include "content/test/test_render_view_host.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/gfx/geometry/size.h"
#include "url/gurl.h"

namespace content {
namespace {
SkBitmap Picture(int width, int height, SkColor color) {
  SkBitmap result;
  result.allocN32Pixels(width, height);
  result.eraseColor(color);
  return result;
}

class CaptureTestView : public TestRenderWidgetHostView {
 public:
  explicit CaptureTestView(RenderWidgetHost* host)
      : TestRenderWidgetHostView(host) {
    surface_id_allocator_.GenerateId();
  }

  bool IsSurfaceAvailableForCopy() override { return true; }
  const viz::LocalSurfaceId& GetLocalSurfaceId() const override {
    return surface_id_allocator_.GetCurrentLocalSurfaceId();
  }
  void ShowWithVisibility(PageVisibilityState visibility) override {
    last_visibility = visibility;
    TestRenderWidgetHostView::ShowWithVisibility(visibility);
  }

  PageVisibilityState last_visibility = PageVisibilityState::kHidden;

 private:
  viz::ParentLocalSurfaceIdAllocator surface_id_allocator_;
};

class PageContextScreenshotCaptureTest : public RenderViewHostTestHarness {
 protected:
  void SetUp() override {
    RenderViewHostTestHarness::SetUp();
    NavigateAndCommit(GURL("https://page.test/"));
    auto* host = web_contents()->GetPrimaryMainFrame()->GetRenderWidgetHost();
    if (auto* old_view = host->GetView()) {
      static_cast<RenderWidgetHostViewBase*>(old_view)->Destroy();
    }
    auto* capture_view = new CaptureTestView(host);
    capture_view->SetSize(gfx::Size(20, 10));
    web_contents()->WasShown();
    web_contents()->WasHidden();
  }

  CaptureTestView* view() {
    return static_cast<CaptureTestView*>(
        web_contents()->GetRenderWidgetHostView());
  }
};
}  // namespace

TEST_F(PageContextScreenshotCaptureTest,
       HiddenCaptureIsKeptUntilAsyncCopyFailure) {
  ASSERT_EQ(Visibility::HIDDEN, web_contents()->GetVisibility());
  ASSERT_FALSE(web_contents()->IsBeingCaptured());
  bool completed = false;
  base::RunLoop run_loop;
  // The native test FrameSinkManager drops the copy request, delivering an
  // asynchronous empty result without needing a GPU.
  CopyPageContextScreenshot(
      *web_contents(), base::BindLambdaForTesting([&](SkBitmap bitmap) {
        completed = true;
        EXPECT_TRUE(bitmap.drawsNothing());
        EXPECT_FALSE(web_contents()->IsBeingCaptured());
        EXPECT_EQ(Visibility::HIDDEN, web_contents()->GetVisibility());
        run_loop.Quit();
      }));
  EXPECT_FALSE(completed);
  EXPECT_TRUE(web_contents()->IsBeingCaptured());
  EXPECT_FALSE(web_contents()->IsBeingVisiblyCaptured());
  EXPECT_EQ(Visibility::HIDDEN, web_contents()->GetVisibility());
  EXPECT_EQ(PageVisibilityState::kHiddenButPainting, view()->last_visibility);
  EXPECT_TRUE(view()->IsShowing());

  run_loop.Run();
  EXPECT_TRUE(completed);
  EXPECT_FALSE(web_contents()->IsBeingCaptured());
  EXPECT_FALSE(view()->IsShowing());
}

TEST_F(PageContextScreenshotCaptureTest, EmptyBoundsReleaseBeforeReply) {
  view()->SetSize(gfx::Size());
  bool completed = false;
  CopyPageContextScreenshot(
      *web_contents(), base::BindLambdaForTesting([&](SkBitmap bitmap) {
        completed = true;
        EXPECT_TRUE(bitmap.drawsNothing());
        EXPECT_FALSE(web_contents()->IsBeingCaptured());
        EXPECT_EQ(Visibility::HIDDEN, web_contents()->GetVisibility());
      }));
  EXPECT_TRUE(completed);
  EXPECT_FALSE(web_contents()->IsBeingCaptured());
  EXPECT_FALSE(view()->IsShowing());
}

TEST(PageContextPopupCaptureTest, ComposesPixelsClippedToMainBounds) {
  auto main = Picture(20, 10, SK_ColorBLUE);
  auto popup = Picture(8, 5, SK_ColorRED);
  auto merged = MergePageContextPopup(std::move(main), popup, gfx::Vector2d(16, 7));
  EXPECT_EQ(SK_ColorBLUE, merged.getColor(15, 7));
  EXPECT_EQ(SK_ColorRED, merged.getColor(16, 7));
  EXPECT_EQ(SK_ColorRED, merged.getColor(19, 9));
  EXPECT_EQ(20, merged.width());
  EXPECT_EQ(10, merged.height());
}

TEST(PageContextPopupCaptureTest, EmptyPopupCannotSilentlyBecomeMainOnly) {
  auto main = Picture(20, 10, SK_ColorBLUE);
  SkBitmap popup;
  const auto merged = MergePageContextPopup(main, popup, gfx::Vector2d());
  EXPECT_TRUE(merged.drawsNothing());
}

TEST(PageContextPopupCaptureTest, NormalPopupPixelsStillCompose) {
  auto main = Picture(20, 10, SK_ColorBLUE);
  auto popup = Picture(8, 5, SK_ColorRED);
  const auto merged = MergePageContextPopup(main, popup, gfx::Vector2d(1, 1));
  EXPECT_EQ(SK_ColorRED, merged.getColor(2, 2));
  EXPECT_EQ(SK_ColorBLUE, merged.getColor(0, 0));
}
}  // namespace content
