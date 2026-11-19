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

#include "arkweb/chromium_ext/services/network/prp_preload/src/page_res_parallel_preload_mgr_impl.h"

#include <memory>
#include <set>
#include <string>
#include <utility>

#include "arkweb/chromium_ext/services/network/prp_preload/include/preload_runner/prpp_request_loader_factory.h"
#include "base/memory/weak_ptr.h"
#include "base/test/bind.h"
#include "base/test/task_environment.h"
#include "net/base/isolation_info.h"
#include "net/proxy_resolution/proxy_config_service_fixed.h"
#include "net/proxy_resolution/proxy_config_with_annotation.h"
#include "net/url_request/url_request_context.h"
#include "net/url_request/url_request_context_builder.h"
#include "services/network/public/mojom/network_context.mojom.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace ohos_prp_preload {
namespace {

constexpr char kCancelOrigin[] = "origin.DEFAULT.Cancel";

class FakePRPPRequestLoaderFactory : public PRPPRequestLoaderFactory {
 public:
  explicit FakePRPPRequestLoaderFactory(std::string main_url)
      : main_url_(std::move(main_url)) {}

  void CreateReqLoaderAndStart(
      const std::shared_ptr<PRRequestInfo>& info,
      std::set<std::string> need_record_header_urls) override {}

  void SetPRPPIsolation(const net::IsolationInfo& isl) override {
    isolation_ = isl;
    ++set_isolation_count_;
  }

  std::shared_ptr<PRPPRequestLoader> GetPRPPReqLoader(
      const network::URLLoaderContext& context,
      const network::ResourceRequest& resource_request,
      std::shared_ptr<PRRequestInfo> req_info_binding) override {
    return nullptr;
  }

  base::WeakPtr<PRPPRequestLoaderFactory> GetWeak() override {
    return weak_factory_.GetWeakPtr();
  }

  const std::string& GetMainUrl() const override { return main_url_; }

  const net::IsolationInfo& isolation() const { return isolation_; }
  int set_isolation_count() const { return set_isolation_count_; }

 private:
  std::string main_url_;
  net::IsolationInfo isolation_;
  int set_isolation_count_ = 0;
  base::WeakPtrFactory<FakePRPPRequestLoaderFactory> weak_factory_{this};
};

net::IsolationInfo MakeIsolationInfo(const std::string& origin) {
  url::Origin frame_origin = url::Origin::Create(GURL(origin));
  return net::IsolationInfo::Create(
      net::IsolationInfo::RequestType::kOther, frame_origin, frame_origin,
      net::SiteForCookies::FromOrigin(frame_origin));
}

}  // namespace

class PRParallelPreloadMgrImplTest : public testing::Test {
 protected:
  void SetUp() override {
    task_environment_ = std::make_unique<base::test::TaskEnvironment>(
        base::test::TaskEnvironment::MainThreadType::DEFAULT);
  }

  void TearDown() override {
    task_environment_.reset();
  }

  std::unique_ptr<net::URLRequestContext> BuildURLRequestContext() {
    net::URLRequestContextBuilder context_builder;
    context_builder.set_proxy_config_service(
        std::make_unique<net::ProxyConfigServiceFixed>(
            net::ProxyConfigWithAnnotation::CreateDirect()));
    return context_builder.Build();
  }

  std::unique_ptr<base::test::TaskEnvironment> task_environment_;
};

TEST_F(PRParallelPreloadMgrImplTest, InitOnlyEnabledForSupportedPreloadMode) {
  PRParallelPreloadMgrImpl preload_mgr;
  preload_mgr.Init(nullptr);

  if (PRParallelPreloadMgr::GetPRParallelPreloadMode() ==
      PRPPreloadMode::NONE) {
    EXPECT_FALSE(preload_mgr.is_inited_);
    preload_mgr.Init(base::SingleThreadTaskRunner::GetCurrentDefault());
    EXPECT_FALSE(preload_mgr.is_inited_);
    return;
  }

  EXPECT_FALSE(preload_mgr.is_inited_);
  preload_mgr.Init(base::SingleThreadTaskRunner::GetCurrentDefault());
  EXPECT_TRUE(preload_mgr.is_inited_);
  preload_mgr.Init(base::SingleThreadTaskRunner::GetCurrentDefault());
  EXPECT_TRUE(preload_mgr.is_inited_);
}

TEST_F(PRParallelPreloadMgrImplTest, StartPageRejectsInvalidRequests) {
  PRParallelPreloadMgrImpl preload_mgr;
  auto url_request_context = BuildURLRequestContext();
  int web_handle = 0;
  const uint64_t handle = reinterpret_cast<uint64_t>(&web_handle);

  auto expect_cancelled = [&preload_mgr, &url_request_context](
                              const std::string& url, uint64_t addr,
                              bool use_no_cache) {
    bool callback_called = false;
    std::string callback_origin;
    preload_mgr.StartPage(
        url, net::NetworkAnonymizationKey(),
        url_request_context->GetWeakPtr(), addr,
        base::BindLambdaForTesting(
            [&callback_called, &callback_origin](const std::string& origin) {
              callback_called = true;
              callback_origin = origin;
            }),
        use_no_cache);
    EXPECT_TRUE(callback_called);
    EXPECT_EQ(callback_origin, kCancelOrigin);
  };
  expect_cancelled("", handle, false);
  expect_cancelled("http://", handle, false);
}

TEST_F(PRParallelPreloadMgrImplTest, StartPageCreatesPageState) {
  PRParallelPreloadMgrImpl preload_mgr;
  preload_mgr.is_inited_ = true;
  auto url_request_context = BuildURLRequestContext();
  int web_handle = 0;
  bool callback_called = false;
  std::string callback_origin;

  preload_mgr.StartPage(
      "page", net::NetworkAnonymizationKey(), url_request_context->GetWeakPtr(),
      reinterpret_cast<uint64_t>(&web_handle),
      base::BindLambdaForTesting([&](const std::string& origin) {
        callback_called = true;
        callback_origin = origin;
      }),
      false);

  EXPECT_EQ(preload_mgr.prp_preload_info_map_.size(), 1U);
  ASSERT_NE(preload_mgr.prp_preload_info_map_.find("page"),
            preload_mgr.prp_preload_info_map_.end());
  EXPECT_TRUE(preload_mgr.prp_preload_info_map_["page"].start_page_);
  EXPECT_NE(preload_mgr.prp_preload_info_map_["page"].rp_preload_ctrler_,
            nullptr);
  EXPECT_EQ(preload_mgr.web_handle_pages_map_.at(&web_handle), "page");

  const bool preload_mode = PRParallelPreloadMgr::GetPRParallelPreloadMode() ==
                            PRPPreloadMode::PRELOAD;
  EXPECT_EQ(callback_called, !preload_mode);
  if (preload_mode) {
    EXPECT_NE(preload_mgr.prp_preload_info_map_["page"].prpp_req_loader_fac_,
              nullptr);
    EXPECT_FALSE(preload_mgr.prp_preload_info_map_["page"].callback_.is_null());
  } else {
    EXPECT_EQ(callback_origin, kCancelOrigin);
    EXPECT_EQ(preload_mgr.prp_preload_info_map_["page"].prpp_req_loader_fac_,
              nullptr);
  }
}

TEST_F(PRParallelPreloadMgrImplTest,
       StartPageHandlesDuplicateAndWebHandleReplacement) {
  PRParallelPreloadMgrImpl preload_mgr;
  preload_mgr.is_inited_ = true;
  auto url_request_context = BuildURLRequestContext();
  int first_handle = 0;
  int second_handle = 0;

  bool existing_callback_called = false;
  preload_mgr.prp_preload_info_map_["existing"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["existing"].callback_ =
      base::BindLambdaForTesting([&](const std::string& origin) {
        existing_callback_called = true;
        EXPECT_EQ(origin, kCancelOrigin);
      });
  preload_mgr.StartPage("existing", net::NetworkAnonymizationKey(),
                        url_request_context->GetWeakPtr(),
                        reinterpret_cast<uint64_t>(&first_handle),
                        base::BindOnce([](const std::string& origin) {}),
                        false);
  EXPECT_TRUE(existing_callback_called);
  EXPECT_TRUE(preload_mgr.web_handle_pages_map_.empty());

  preload_mgr.prp_preload_info_map_["old_page"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["old_page"].rp_preload_ctrler_ =
      base::WrapRefCounted(new (std::nothrow) ResParallelPreloadCtrler(
          "old_page", net::NetworkAnonymizationKey(), nullptr,
          base::BindRepeating([](const std::string& origin) {})));
  preload_mgr.web_handle_pages_map_[&first_handle] = "old_page";
  preload_mgr.StartPage("new_page", net::NetworkAnonymizationKey(),
                        url_request_context->GetWeakPtr(),
                        reinterpret_cast<uint64_t>(&first_handle),
                        base::BindOnce([](const std::string& origin) {}),
                        false);
  EXPECT_EQ(preload_mgr.prp_preload_info_map_.count("old_page"), 0U);
  EXPECT_EQ(preload_mgr.prp_preload_info_map_.count("new_page"), 1U);
  EXPECT_EQ(preload_mgr.web_handle_pages_map_.at(&first_handle), "new_page");

  preload_mgr.prp_page_url_["short_url"] = "redirect_url";
  preload_mgr.prp_preload_info_map_["redirect_url"].start_page_ = true;
  preload_mgr.web_handle_pages_map_[&second_handle] = "another_page";
  preload_mgr.StartPage("short_url", net::NetworkAnonymizationKey(),
                        url_request_context->GetWeakPtr(),
                        reinterpret_cast<uint64_t>(&second_handle),
                        base::BindOnce([](const std::string& origin) {}),
                        false);
  EXPECT_EQ(preload_mgr.web_handle_pages_map_.at(&second_handle),
            "another_page");
  EXPECT_EQ(preload_mgr.prp_preload_info_map_.count("short_url"), 0U);
}

TEST_F(PRParallelPreloadMgrImplTest, StopPageRemovesPageAndWebHandle) {
  PRParallelPreloadMgrImpl preload_mgr;
  int web_handle = 0;
  bool callback_called = false;

  preload_mgr.StopPage(reinterpret_cast<uint64_t>(&web_handle));
  EXPECT_TRUE(preload_mgr.web_handle_pages_map_.empty());

  preload_mgr.is_inited_ = true;
  preload_mgr.StopPage(0);
  EXPECT_TRUE(preload_mgr.web_handle_pages_map_.empty());

  preload_mgr.prp_preload_info_map_["page"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["page"].rp_preload_ctrler_ =
      base::WrapRefCounted(new (std::nothrow) ResParallelPreloadCtrler(
          "page", net::NetworkAnonymizationKey(), nullptr,
          base::BindRepeating([](const std::string& origin) {})));
  preload_mgr.prp_preload_info_map_["page"].callback_ =
      base::BindLambdaForTesting([&](const std::string& origin) {
        callback_called = true;
        EXPECT_EQ(origin, kCancelOrigin);
      });
  preload_mgr.prp_page_url_["alias"] = "page";
  preload_mgr.web_handle_pages_map_[&web_handle] = "page";

  preload_mgr.StopPage(reinterpret_cast<uint64_t>(&web_handle));
  EXPECT_TRUE(callback_called);
  EXPECT_TRUE(preload_mgr.prp_preload_info_map_.empty());
  EXPECT_TRUE(preload_mgr.web_handle_pages_map_.empty());
  EXPECT_TRUE(preload_mgr.prp_page_url_.empty());
}

TEST_F(PRParallelPreloadMgrImplTest, UpdateRedirectUrlMaintainsUrlMappings) {
  PRParallelPreloadMgrImpl preload_mgr;
  preload_mgr.UpdateRedirectUrl("origin", "redirect", true);
  EXPECT_TRUE(preload_mgr.prp_page_url_.empty());

  preload_mgr.is_inited_ = true;
  preload_mgr.UpdateRedirectUrl("missing", "redirect", true);
  EXPECT_TRUE(preload_mgr.prp_page_url_.empty());

  preload_mgr.prp_preload_info_map_["origin"].start_page_ = true;
  preload_mgr.UpdateRedirectUrl("origin", "redirect");
  EXPECT_EQ(preload_mgr.prp_page_url_.at("redirect"), "origin");

  preload_mgr.prp_preload_info_map_["origin"].start_page_ = false;
  preload_mgr.UpdateRedirectUrl("origin", "not_added");
  EXPECT_EQ(preload_mgr.prp_page_url_.count("not_added"), 0U);

  preload_mgr.prp_page_url_.clear();
  preload_mgr.prp_page_url_["origin"] = "target";
  preload_mgr.prp_preload_info_map_["target"].start_page_ = true;
  preload_mgr.UpdateRedirectUrl("origin", "redirect", true);
  EXPECT_EQ(preload_mgr.prp_page_url_.count("origin"), 0U);
  EXPECT_EQ(preload_mgr.prp_page_url_.at("redirect"), "target");

  preload_mgr.prp_page_url_.clear();
  preload_mgr.prp_page_url_["origin"] = "stopped_target";
  preload_mgr.prp_preload_info_map_["stopped_target"].start_page_ = false;
  preload_mgr.UpdateRedirectUrl("origin", "redirect", true);
  EXPECT_EQ(preload_mgr.prp_page_url_.at("origin"), "stopped_target");
  EXPECT_EQ(preload_mgr.prp_page_url_.count("redirect"), 0U);
}

TEST_F(PRParallelPreloadMgrImplTest, DoRmPageUrlRemovesAllMatchingMappings) {
  PRParallelPreloadMgrImpl preload_mgr;
  preload_mgr.prp_page_url_["one"] = "target";
  preload_mgr.prp_page_url_["two"] = "other";
  preload_mgr.prp_page_url_["three"] = "target";
  preload_mgr.DoRmPageUrl("target");
  EXPECT_EQ(preload_mgr.prp_page_url_.size(), 3U);

  preload_mgr.is_inited_ = true;
  preload_mgr.DoRmPageUrl("target");
  ASSERT_EQ(preload_mgr.prp_page_url_.size(), 1U);
  EXPECT_EQ(preload_mgr.prp_page_url_.at("two"), "other");
  preload_mgr.DoRmPageUrl("missing");
  EXPECT_EQ(preload_mgr.prp_page_url_.size(), 1U);
}

TEST_F(PRParallelPreloadMgrImplTest, SetPageOriginUpdatesFactoryOnce) {
  PRParallelPreloadMgrImpl preload_mgr;
  net::IsolationInfo isolation = MakeIsolationInfo("https://frame.example");
  auto factory = std::make_shared<FakePRPPRequestLoaderFactory>("page");
  preload_mgr.prp_preload_info_map_["page"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["page"].rp_preload_ctrler_ =
      base::WrapRefCounted(new (std::nothrow) ResParallelPreloadCtrler(
          "page", net::NetworkAnonymizationKey(), nullptr,
          base::BindRepeating([](const std::string& origin) {})));
  preload_mgr.prp_preload_info_map_["page"].prpp_req_loader_fac_ = factory;

  preload_mgr.SetPageOrigin("page", isolation);
  EXPECT_FALSE(preload_mgr.prp_preload_info_map_["page"].page_origin_ready_);
  EXPECT_EQ(factory->set_isolation_count(), 0);

  preload_mgr.is_inited_ = true;
  preload_mgr.SetPageOrigin("page", net::IsolationInfo());
  EXPECT_FALSE(preload_mgr.prp_preload_info_map_["page"].page_origin_ready_);

  preload_mgr.prp_preload_info_map_["without_factory"].start_page_ = true;
  preload_mgr.SetPageOrigin("without_factory", isolation);
  EXPECT_FALSE(
      preload_mgr.prp_preload_info_map_["without_factory"].page_origin_ready_);

  preload_mgr.SetPageOrigin("page", isolation);
  EXPECT_TRUE(preload_mgr.prp_preload_info_map_["page"].page_origin_ready_);
  EXPECT_TRUE(factory->isolation().IsEqualForTesting(isolation));
  EXPECT_EQ(factory->set_isolation_count(), 1);

  net::IsolationInfo second_isolation =
      MakeIsolationInfo("https://other.example");
  preload_mgr.SetPageOrigin("page", second_isolation);
  EXPECT_EQ(factory->set_isolation_count(), 1);
  EXPECT_TRUE(factory->isolation().IsEqualForTesting(isolation));
}

TEST_F(PRParallelPreloadMgrImplTest, SetURLLoaderFactoryParamUpdatesReadyPage) {
  PRParallelPreloadMgrImpl preload_mgr;
  net::IsolationInfo isolation = MakeIsolationInfo("https://page.example");
  auto factory = std::make_shared<FakePRPPRequestLoaderFactory>("page");
  preload_mgr.prp_preload_info_map_["page"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["page"].rp_preload_ctrler_ =
      base::WrapRefCounted(new (std::nothrow) ResParallelPreloadCtrler(
          "page", net::NetworkAnonymizationKey(), nullptr,
          base::BindRepeating([](const std::string& origin) {})));
  preload_mgr.prp_preload_info_map_["page"].prpp_req_loader_fac_ = factory;

  preload_mgr.SetURLLoaderFactoryParam(nullptr);
  preload_mgr.is_inited_ = true;
  preload_mgr.SetURLLoaderFactoryParam(nullptr);
  EXPECT_FALSE(preload_mgr.prp_preload_info_map_["page"].page_origin_ready_);

  preload_mgr.prp_preload_info_map_["without_factory"].start_page_ = true;
  network::mojom::URLLoaderFactoryParamsPtr missing_factory_params =
      network::mojom::URLLoaderFactoryParams::New();
  missing_factory_params->main_url = "without_factory";
  missing_factory_params->isolation_info = isolation;
  preload_mgr.SetURLLoaderFactoryParam(std::move(missing_factory_params));
  EXPECT_FALSE(
      preload_mgr.prp_preload_info_map_["without_factory"].page_origin_ready_);

  network::mojom::URLLoaderFactoryParamsPtr params =
      network::mojom::URLLoaderFactoryParams::New();
  params->main_url = "page";
  params->isolation_info = isolation;
  preload_mgr.SetURLLoaderFactoryParam(std::move(params));
  EXPECT_TRUE(preload_mgr.prp_preload_info_map_["page"].page_origin_ready_);
  EXPECT_TRUE(factory->isolation().IsEqualForTesting(isolation));
  EXPECT_EQ(factory->set_isolation_count(), 1);

  network::mojom::URLLoaderFactoryParamsPtr second_params =
      network::mojom::URLLoaderFactoryParams::New();
  second_params->main_url = "page";
  second_params->isolation_info = MakeIsolationInfo("https://second.example");
  preload_mgr.SetURLLoaderFactoryParam(std::move(second_params));
  EXPECT_EQ(factory->set_isolation_count(), 1);
}

TEST_F(PRParallelPreloadMgrImplTest, GetRequestLoaderFactoryFollowsRedirect) {
  PRParallelPreloadMgrImpl preload_mgr;
  auto factory = std::make_shared<FakePRPPRequestLoaderFactory>("target");
  preload_mgr.prp_preload_info_map_["target"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["target"].prpp_req_loader_fac_ = factory;

  EXPECT_EQ(preload_mgr.GetRequestLoaderFactory("target").get(), nullptr);

  preload_mgr.is_inited_ = true;
  EXPECT_EQ(preload_mgr.GetRequestLoaderFactory("missing").get(), nullptr);
  EXPECT_EQ(preload_mgr.GetRequestLoaderFactory("target").get(),
            factory->GetWeak().get());

  preload_mgr.prp_page_url_["alias"] = "target";
  EXPECT_EQ(preload_mgr.GetRequestLoaderFactory("alias").get(),
            factory->GetWeak().get());

  preload_mgr.prp_preload_info_map_["target"].start_page_ = false;
  EXPECT_EQ(preload_mgr.GetRequestLoaderFactory("target").get(), nullptr);
}

TEST_F(PRParallelPreloadMgrImplTest, OnPageOriginRunsStoredCallback) {
  PRParallelPreloadMgrImpl preload_mgr;
  bool empty_origin_called = false;
  bool origin_called = false;
  std::string received_origin;
  preload_mgr.prp_preload_info_map_["page"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["page"].callback_ =
      base::BindLambdaForTesting([&](const std::string& origin) {
        origin_called = true;
        received_origin = origin;
      });

  preload_mgr.OnPageOrigin("page", "ignored");
  EXPECT_FALSE(origin_called);

  preload_mgr.is_inited_ = true;
  preload_mgr.OnPageOrigin("page", "https://page.example");
  EXPECT_TRUE(origin_called);
  EXPECT_EQ(received_origin, "https://page.example");

  preload_mgr.prp_preload_info_map_["empty"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["empty"].callback_ =
      base::BindLambdaForTesting([&](const std::string& origin) {
        empty_origin_called = true;
        EXPECT_EQ(origin, kCancelOrigin);
      });
  preload_mgr.OnPageOrigin("empty", "");
  EXPECT_TRUE(empty_origin_called);
}

TEST_F(PRParallelPreloadMgrImplTest, ControllerTimeoutStopsPage) {
  PRParallelPreloadMgrImpl preload_mgr;
  int web_handle = 0;
  preload_mgr.prp_preload_info_map_["page"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["page"].rp_preload_ctrler_ =
      base::WrapRefCounted(new (std::nothrow) ResParallelPreloadCtrler(
          "page", net::NetworkAnonymizationKey(), nullptr,
          base::BindRepeating([](const std::string& origin) {})));
  preload_mgr.web_handle_pages_map_[&web_handle] = "page";

  preload_mgr.OnRPPCtrlerTimeout("page");
  EXPECT_EQ(preload_mgr.prp_preload_info_map_.count("page"), 1U);

  preload_mgr.net_task_runner_ =
      base::SingleThreadTaskRunner::GetCurrentDefault();
  preload_mgr.OnRPPCtrlerTimeout("page");
  task_environment_->RunUntilIdle();
  EXPECT_EQ(preload_mgr.prp_preload_info_map_.count("page"), 0U);

  preload_mgr.DoRPPCtrlerTimeout("missing");
  EXPECT_TRUE(preload_mgr.prp_preload_info_map_.empty());
}

TEST_F(PRParallelPreloadMgrImplTest, FindCurPreloadInfoAndRunHandlesRedirects) {
  PRParallelPreloadMgrImpl preload_mgr;
  int call_count = 0;
  preload_mgr.FindCurPreloadInfoAndRun(
      "missing", [&](PRParallelPreloadMgrImpl::PRParallelPreloadInfo& info) {
        ++call_count;
      });
  EXPECT_EQ(call_count, 0);

  preload_mgr.prp_preload_info_map_["direct"].start_page_ = false;
  preload_mgr.FindCurPreloadInfoAndRun(
      "direct", [&](PRParallelPreloadMgrImpl::PRParallelPreloadInfo& info) {
        ++call_count;
      });
  EXPECT_EQ(call_count, 0);

  preload_mgr.prp_page_url_["alias"] = "target";
  preload_mgr.prp_preload_info_map_["target"].start_page_ = true;
  preload_mgr.FindCurPreloadInfoAndRun(
      "alias", [&](PRParallelPreloadMgrImpl::PRParallelPreloadInfo& info) {
        ++call_count;
        EXPECT_TRUE(info.start_page_);
      });
  EXPECT_EQ(call_count, 1);

  preload_mgr.prp_page_url_["middle"] = "alias";
  preload_mgr.FindCurPreloadInfoAndRun(
      "middle", [&](PRParallelPreloadMgrImpl::PRParallelPreloadInfo& info) {
        ++call_count;
      });
  EXPECT_EQ(call_count, 1);

  preload_mgr.prp_page_url_["one_hop"] = "second_hop";
  preload_mgr.prp_page_url_["second_hop"] = "target";
  preload_mgr.FindCurPreloadInfoAndRun(
      "one_hop", [&](PRParallelPreloadMgrImpl::PRParallelPreloadInfo& info) {
        ++call_count;
      });
  EXPECT_EQ(call_count, 1);
}

TEST_F(PRParallelPreloadMgrImplTest, IsPageAlreadyStartedReplacesCallback) {
  PRParallelPreloadMgrImpl preload_mgr;
  PageOriginCallback empty_callback;
  PageOriginCallback callback =
      base::BindOnce([](const std::string& origin) {});
  EXPECT_FALSE(preload_mgr.IsPageAlreadyStarted("page", empty_callback));
  EXPECT_TRUE(empty_callback.is_null());

  preload_mgr.prp_preload_info_map_["page"].start_page_ = true;
  EXPECT_TRUE(preload_mgr.IsPageAlreadyStarted("page", callback));
  EXPECT_TRUE(callback.is_null());
  EXPECT_FALSE(preload_mgr.prp_preload_info_map_["page"].callback_.is_null());

  PageOriginCallback empty_replacement;
  EXPECT_TRUE(preload_mgr.IsPageAlreadyStarted("page", empty_replacement));
  EXPECT_TRUE(preload_mgr.prp_preload_info_map_["page"].callback_.is_null());
}

TEST_F(PRParallelPreloadMgrImplTest,
       UpdateAndCacheOperationsTolerateMissingState) {
  PRParallelPreloadMgrImpl preload_mgr;
  auto info = std::make_shared<PRRequestInfo>();
  const base::Time now = base::Time::Now();

  preload_mgr.UpdateResRequestInfo("page", info);
  preload_mgr.UpdateIdlePrerequestCount("page");
  preload_mgr.RemoveCache(now, now);

  preload_mgr.is_inited_ = true;
  preload_mgr.prp_preload_info_map_["page"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["page"].rp_preload_ctrler_ =
      base::WrapRefCounted(new (std::nothrow) ResParallelPreloadCtrler(
          "page", net::NetworkAnonymizationKey(), nullptr,
          base::BindRepeating([](const std::string& origin) {})));
  preload_mgr.UpdateResRequestInfo("page", info);
  preload_mgr.UpdateIdlePrerequestCount("page");
  EXPECT_TRUE(preload_mgr.prp_preload_info_map_.at("page").start_page_);

  preload_mgr.sth_task_runner_ =
      base::SingleThreadTaskRunner::GetCurrentDefault();
  preload_mgr.RemoveCache(now, now);
  task_environment_->RunUntilIdle();
  EXPECT_EQ(preload_mgr.prp_preload_info_map_.count("page"), 1U);
}

TEST_F(PRParallelPreloadMgrImplTest,
       StopPageInternalWithInactivePageAndTaskRunner) {
  PRParallelPreloadMgrImpl preload_mgr;
  int web_handle = 0;

  preload_mgr.is_inited_ = true;
  preload_mgr.sth_task_runner_ = base::SingleThreadTaskRunner::GetCurrentDefault();

  preload_mgr.prp_preload_info_map_["page"].start_page_ = false;
  preload_mgr.prp_preload_info_map_["page"].rp_preload_ctrler_ =
      base::WrapRefCounted(new (std::nothrow) ResParallelPreloadCtrler(
          "page", net::NetworkAnonymizationKey(), nullptr,
          base::BindRepeating([](const std::string& origin) {})));
  preload_mgr.web_handle_pages_map_[&web_handle] = "page";

  preload_mgr.StopPage(reinterpret_cast<uint64_t>(&web_handle));
  EXPECT_EQ(preload_mgr.prp_preload_info_map_.count("page"), 1U);
  EXPECT_TRUE(preload_mgr.web_handle_pages_map_.empty());

  int web_handle2 = 0;
  bool callback_called = false;
  preload_mgr.prp_preload_info_map_["page2"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["page2"].rp_preload_ctrler_ =
      base::WrapRefCounted(new (std::nothrow) ResParallelPreloadCtrler(
          "page2", net::NetworkAnonymizationKey(), nullptr,
          base::BindRepeating([](const std::string& origin) {})));
  preload_mgr.prp_preload_info_map_["page2"].callback_ =
      base::BindLambdaForTesting([&](const std::string& origin) {
        callback_called = true;
        EXPECT_EQ(origin, kCancelOrigin);
      });
  preload_mgr.web_handle_pages_map_[&web_handle2] = "page2";

  preload_mgr.StopPage(reinterpret_cast<uint64_t>(&web_handle2));
  EXPECT_TRUE(callback_called);
  EXPECT_EQ(preload_mgr.prp_preload_info_map_.count("page2"), 0U);

  task_environment_->RunUntilIdle();
}

TEST_F(PRParallelPreloadMgrImplTest,
       StartPageSameUrlForExistingWebHandleSkipsReplacement) {
  PRParallelPreloadMgrImpl preload_mgr;
  preload_mgr.is_inited_ = true;
  auto url_request_context = BuildURLRequestContext();
  int web_handle = 0;

  bool existing_callback_called = false;
  preload_mgr.prp_preload_info_map_["same_url"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["same_url"].rp_preload_ctrler_ =
      base::WrapRefCounted(new (std::nothrow) ResParallelPreloadCtrler(
          "same_url", net::NetworkAnonymizationKey(), nullptr,
          base::BindRepeating([](const std::string& origin) {})));
  preload_mgr.prp_preload_info_map_["same_url"].callback_ =
      base::BindLambdaForTesting([&](const std::string& origin) {
        existing_callback_called = true;
        EXPECT_EQ(origin, kCancelOrigin);
      });
  preload_mgr.web_handle_pages_map_[&web_handle] = "same_url";

  preload_mgr.StartPage(
      "same_url", net::NetworkAnonymizationKey(),
      url_request_context->GetWeakPtr(),
      reinterpret_cast<uint64_t>(&web_handle),
      base::BindOnce([](const std::string& origin) {}),
      false);

  EXPECT_TRUE(existing_callback_called);
}

TEST_F(PRParallelPreloadMgrImplTest, StartPageRejectsUseNoCacheAndNullHandle) {
  PRParallelPreloadMgrImpl preload_mgr;
  preload_mgr.is_inited_ = true;
  auto url_request_context = BuildURLRequestContext();
  int web_handle = 0;

  bool null_handle_called = false;
  preload_mgr.StartPage(
      "page", net::NetworkAnonymizationKey(),
      url_request_context->GetWeakPtr(), 0,
      base::BindLambdaForTesting([&](const std::string& origin) {
        null_handle_called = true;
        EXPECT_EQ(origin, kCancelOrigin);
      }),
      false);
  EXPECT_TRUE(null_handle_called);
  EXPECT_TRUE(preload_mgr.prp_preload_info_map_.empty());

  bool no_cache_called = false;
  preload_mgr.StartPage(
      "page", net::NetworkAnonymizationKey(),
      url_request_context->GetWeakPtr(),
      reinterpret_cast<uint64_t>(&web_handle),
      base::BindLambdaForTesting([&](const std::string& origin) {
        no_cache_called = true;
        EXPECT_EQ(origin, kCancelOrigin);
      }),
      true);
  EXPECT_TRUE(no_cache_called);
  EXPECT_TRUE(preload_mgr.prp_preload_info_map_.empty());
}

TEST_F(PRParallelPreloadMgrImplTest, StartPageRejectsWhenMaxPageCountReached) {
  PRParallelPreloadMgrImpl preload_mgr;
  preload_mgr.is_inited_ = true;
  auto url_request_context = BuildURLRequestContext();
  for (size_t i = 0; i < 100; ++i) {
    preload_mgr.prp_preload_info_map_["page" + std::to_string(i)].start_page_ =
        true;
  }

  int web_handle = 0;
  bool callback_called = false;
  preload_mgr.StartPage(
      "extra_page", net::NetworkAnonymizationKey(),
      url_request_context->GetWeakPtr(),
      reinterpret_cast<uint64_t>(&web_handle),
      base::BindLambdaForTesting([&](const std::string& origin) {
        callback_called = true;
        EXPECT_EQ(origin, kCancelOrigin);
      }),
      false);
  EXPECT_TRUE(callback_called);
  EXPECT_EQ(preload_mgr.prp_preload_info_map_.size(), 100U);
}

TEST_F(PRParallelPreloadMgrImplTest, GetRequestLoaderFactoryWithoutFactory) {
  PRParallelPreloadMgrImpl preload_mgr;
  preload_mgr.is_inited_ = true;
  preload_mgr.prp_preload_info_map_["page"].start_page_ = true;
  preload_mgr.prp_preload_info_map_["page"].rp_preload_ctrler_ =
      base::WrapRefCounted(new (std::nothrow) ResParallelPreloadCtrler(
          "page", net::NetworkAnonymizationKey(), nullptr,
          base::BindRepeating([](const std::string& origin) {})));

  EXPECT_EQ(preload_mgr.GetRequestLoaderFactory("page").get(), nullptr);
}

TEST_F(PRParallelPreloadMgrImplTest, GetInstanceReturnsGlobalManager) {
  PRParallelPreloadMgr& instance = PRParallelPreloadMgr::GetInstance();
  EXPECT_EQ(&instance, &PRParallelPreloadMgr::GetInstance());
}

}  // namespace ohos_prp_preload
