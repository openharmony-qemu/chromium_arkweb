// Copyright (c) 2026 Huawei Device Co., Ltd. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/media/ohos/cdm/media_drm_storage_factory.h"

#include <optional>
#include <utility>

#include "base/run_loop.h"
#include "base/unguessable_token.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/test/base/platform_browser_test.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/navigation_simulator.h"
#include "media/mojo/mojom/media_drm_storage.mojom.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "url/gurl.h"

namespace {

class MediaDrmStorageFactoryTest : public PlatformBrowserTest {
 public:
  MediaDrmStorageFactoryTest() = default;
  ~MediaDrmStorageFactoryTest() override = default;

  // Creates a WebContents under the browser profile and commits |url| as the
  // main frame navigation. Returns the raw pointer and keeps the WebContents
  // alive in |web_contents_|.
  content::RenderFrameHost* CreateMainFrameCommittedTo(const GURL& url) {
    web_contents_ = content::WebContents::Create(
        content::WebContents::CreateParams(browser()->profile()));
    content::NavigationSimulator::NavigateAndCommitFromBrowser(
        web_contents_.get(), url);
    return web_contents_->GetPrimaryMainFrame();
  }

 private:
  std::unique_ptr<content::WebContents> web_contents_;
};

// Verifies the normal factory path: CreateMediaDrmStorage() binds a
// MediaDrmStorage instance for a non-opaque origin and Initialize() obtains
// an unguessable origin id (CreateOriginId "unprovisioned" path).
IN_PROC_BROWSER_TEST_F(MediaDrmStorageFactoryTest,
                       CreateMediaDrmStorage_NormalPath) {
  content::RenderFrameHost* rfh =
      CreateMainFrameCommittedTo(GURL("https://example.com/"));
  ASSERT_TRUE(rfh);
  ASSERT_FALSE(rfh->GetLastCommittedOrigin().opaque());

  mojo::Remote<media::mojom::MediaDrmStorage> storage;
  CreateMediaDrmStorage(rfh, storage.BindNewPipeAndPassReceiver());
  ASSERT_TRUE(storage.is_connected());

  base::RunLoop loop;
  storage->Initialize(base::BindOnce(
      [](base::RunLoop* loop, bool success,
         const std::optional<base::UnguessableToken>& origin_id) {
        EXPECT_TRUE(success);
        EXPECT_TRUE(origin_id.has_value());
        EXPECT_FALSE(origin_id->is_empty());
        loop->Quit();
      },
      &loop));
  loop.Run();
  storage.reset();
}

// Verifies Initialize() twice returns the same (persisted) origin id through
// the factory-created storage instance.
IN_PROC_BROWSER_TEST_F(MediaDrmStorageFactoryTest,
                       CreateMediaDrmStorage_InitializeIsIdempotent) {
  content::RenderFrameHost* rfh =
      CreateMainFrameCommittedTo(GURL("https://example.org/"));
  ASSERT_TRUE(rfh);

  mojo::Remote<media::mojom::MediaDrmStorage> storage;
  CreateMediaDrmStorage(rfh, storage.BindNewPipeAndPassReceiver());
  ASSERT_TRUE(storage.is_connected());

  base::RunLoop loop;
  std::optional<base::UnguessableToken> first_origin_id;
  storage->Initialize(base::BindOnce(
      [](base::RunLoop* loop, std::optional<base::UnguessableToken>* out,
         bool success, const std::optional<base::UnguessableToken>& origin_id) {
        EXPECT_TRUE(success);
        *out = origin_id;
        loop->Quit();
      },
      &loop, &first_origin_id));
  loop.Run();
  ASSERT_TRUE(first_origin_id.has_value());

  storage->Initialize(base::BindOnce(
      [](base::RunLoop* loop, const base::UnguessableToken& expected,
         bool success, const std::optional<base::UnguessableToken>& origin_id) {
        EXPECT_TRUE(success);
        ASSERT_TRUE(origin_id.has_value());
        EXPECT_EQ(expected, *origin_id);
        loop->Quit();
      },
      &loop, *first_origin_id));
  loop.Run();
  storage.reset();
}

// Verifies the early-return branch: an opaque origin (about:blank committed
// without an initiator) makes CreateMediaDrmStorage() drop the receiver, so
// the client-end pipe gets disconnected.
IN_PROC_BROWSER_TEST_F(MediaDrmStorageFactoryTest,
                       CreateMediaDrmStorage_OpaqueOrigin) {
  content::RenderFrameHost* rfh =
      CreateMainFrameCommittedTo(GURL("about:blank"));
  ASSERT_TRUE(rfh);
  ASSERT_TRUE(rfh->GetLastCommittedOrigin().opaque());

  mojo::Remote<media::mojom::MediaDrmStorage> storage;
  CreateMediaDrmStorage(rfh, storage.BindNewPipeAndPassReceiver());
  // |storage| was never bound by the implementation; the receiver is dropped
  // when the function returns, so the client remote disconnects.
  base::RunLoop().RunUntilIdle();
  EXPECT_FALSE(storage.is_connected());
}

}  // namespace
