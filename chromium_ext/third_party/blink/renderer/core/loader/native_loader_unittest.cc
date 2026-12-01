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

#include "arkweb/chromium_ext/media/mojo/mojom/native_bridge.mojom.h"
#define protected public
#include "arkweb/chromium_ext/third_party/blink/renderer/core/html/html_plugin_element_utils.h"
#undef protected
#include "arkweb/chromium_ext/third_party/blink/renderer/core/frame/local_frame_client_impl_utils.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/renderer/core/frame/frame_test_helpers.h"
#include "third_party/blink/renderer/core/frame/settings.h"
#include "third_party/blink/renderer/core/html/html_embed_element.h"
#include "third_party/blink/renderer/core/html/html_object_element.h"
#include "third_party/blink/renderer/core/html/html_param_element.h"
#include "third_party/blink/renderer/core/html/html_native_loader.h"
#include "third_party/blink/renderer/core/html/html_plugin_element.h"
#include "third_party/blink/renderer/core/loader/native_loader.h"
#include "third_party/blink/renderer/core/testing/page_test_base.h"

extern "C" __attribute__((weak)) int __llvm_profile_write_file(void);

using ::testing::_;


namespace blink {

class MockFrameClient : public LocalFrameClientImplUtils {
 public:
  MOCK_METHOD2(CreateWebNativeBridge,
               std::unique_ptr<WebNativeBridge>(WebNativeClient&, NativeLoader*));
};

// NOTE: Must not be named `MockCcLayer`: html_plugin_element_utils_unittest.cc
// defines another `blink::MockCcLayer` with an extra std::unique_ptr member,
// and the linker would silently merge the two destructor/vtable symbols (ODR
// violation), crashing in ~NativeLoaderTest when the wrong destructor frees a
// pointer that does not exist in this class.
class NativeLoaderMockCcLayer : public cc::Layer {
 public:
  explicit NativeLoaderMockCcLayer() : cc::Layer() {}

  MOCK_METHOD1(SetNativeEmbedOverlayInfinity, void(bool));
  MOCK_METHOD1(SetNativeEmbedOverlay, void(bool));
  MOCK_METHOD0(SetNeedsCommit, void());
  MOCK_METHOD0(SetNeedsPushProperties, void());
  MOCK_METHOD0(SetNeedsDisplay, void());
};

class MockWebNativeBridge : public WebNativeBridge {
 public:
  MOCK_METHOD0(StartPipeline, void());
  MOCK_METHOD1(OnLayerRectChange, void(const gfx::Rect& rect));
  MOCK_METHOD1(OnLayerRectVisibilityChange, void(bool visibility));
  MOCK_METHOD1(CleanupVisibilityForRemovedLayer, void(bool visibility));
  MOCK_METHOD0(GetDelegateId, int());
  MOCK_CONST_METHOD0(NaturalSize, gfx::Size());
  MOCK_METHOD1(SetStretchContentToFillBounds, void(bool));
  MOCK_METHOD1(UpdateDeviceScaleFactor, void(float));
};

class NativeLoaderTest : public PageTestBase {
 protected:
  void SetUp() override {
    EnableCompositing();
    PageTestBase::SetUp();
    web_view_helper_.Initialize();
    GetFrame().GetSettings()->SetNativeEmbedModeEnabled(true);
    GetDocument().body()->SetHTMLUnsafeWithoutTrustedTypes("<embed id='test-plugin' type='test/native'>");
    plugin_element = DynamicTo<HTMLPlugInElement>(GetDocument().getElementById(AtomicString("test-plugin")));
    loader_ = MakeGarbageCollected<HTMLNativeLoader>(plugin_element);
  }

  void TearDown() override {
    loader_->SetCcLayer(nullptr);
    web_view_helper_.Reset();
  }

  Document& GetDocument() {
    return *static_cast<Document*>(
        web_view_helper_.LocalMainFrame()->GetDocument());
  }

  gfx::Rect TransformRect(gfx::Rect rect) {
    return loader_->TransformRect(rect);
  }

  void ClearNativeResource() {
    loader_->ClearNativeResource();
  }

  void SetFirstUpdateVisibility(bool value) {
    loader_->first_update_visibility_ = value;
  }

  void AddNativeBridgeObserverAndPassReceiver() {
    loader_->AddNativeBridgeObserverAndPassReceiver();
  }

  void ResetMojoState() {
    loader_->ResetMojoState();
  }

  void ContextDestroyed() {
    loader_->ContextDestroyed();
  }

  void GetNativeBridgeHostRemote() {
    loader_->GetNativeBridgeHostRemote();
  }

  void ReportFirstPaintTime(
    const viz::FrameTimingDetails& frame_timing_details) {
    loader_->ReportFirstPaintTime(frame_timing_details);
  }

  void SetParamUpdateTaskPending(bool flag) {
    loader_->param_update_task_pending_ = flag;
  }

  void SetNativeEmbedId(int id) {
    loader_->native_embed_id_ = id;
  }

  void SetCcLayerUpdated(bool updated) {
    loader_->cc_layer_update_ = updated;
  }

  void ClearObserverRemoteSet() {
    loader_->native_bridge_observer_remote_set_ = nullptr;
  }

  void SetWebNativeBridge(std::unique_ptr<WebNativeBridge> bridge) {
    loader_->web_native_bridge_ = std::move(bridge);
  }

  void SetPluginElementNull() { loader_->plugin_element_ = nullptr; }

  void RestorePluginElement(HTMLPlugInElement* element) {
    loader_->plugin_element_ = element;
  }

  void ProcessParamChanges(const Vector<ParamChangeInfo>& changes) {
    loader_->ProcessParamChanges(changes);
  }

  void SetBoundingRect(const gfx::Rect& rect) {
    loader_->bounding_rect_ = rect;
  }

  void AddPendingParamChange(const String& name) {
    auto item = media::mojom::blink::NativeEmbedParamItem::New();
    item->status = media::mojom::blink::NativeEmbedParamStatus::kAdd;
    item->name = name;
    item->value = "1";
    loader_->pending_param_changes_.push_back(std::move(item));
  }

  void AttachLoaderToNewFrame() { loader_->AttachToNewFrame(); }

  HTMLPlugInElement* plugin_element;
  Persistent<HTMLNativeLoader> loader_;
  NativeLoaderMockCcLayer mock_cc_layer_;
  frame_test_helpers::WebViewHelper web_view_helper_;
};

TEST_F(NativeLoaderTest, LoadResource_WithValidFrame) {
  loader_->ScheduleLoadResource();
}

TEST_F(NativeLoaderTest, TransformRect_WithLayoutObject) {
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_FALSE(result.IsEmpty());
}

TEST_F(NativeLoaderTest, TransformRect_WithoutLayoutObject) {
  loader_->current_plugin_element()->remove();
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_EQ(result, input_rect);
}

TEST_F(NativeLoaderTest, OnCreateNativeSurface_WithCcLayer) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

TEST_F(NativeLoaderTest, OnCreateNativeSurface_WithCcLayer001) {
  loader_->SetCcLayer(&mock_cc_layer_);
  SetFirstUpdateVisibility(true);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

TEST_F(NativeLoaderTest, OnCreateNativeSurface_NoCcLayer) {
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

TEST_F(NativeLoaderTest, OnLayerRectChange_NoObservers) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnLayerRectChange(gfx::Rect(10, 10, 100, 100));
}

TEST_F(NativeLoaderTest, OnLayerRectChange_WithObservers) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
  loader_->OnLayerRectChange(gfx::Rect(10, 10, 100, 100));
}

TEST_F(NativeLoaderTest, OnDestroyNativeSurface_WithObservers) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
  loader_->OnDestroyNativeSurface();
}

TEST_F(NativeLoaderTest, OnDestroyNativeSurface_NoObservers) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnDestroyNativeSurface();
}

TEST_F(NativeLoaderTest, Repaint_WithCcLayer) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->Repaint();
}

TEST_F(NativeLoaderTest, Repaint_NoCcLayer) {
  loader_->Repaint();
}

TEST_F(NativeLoaderTest, SetCcLayer_SameLayer) {
  loader_->SetCcLayer(&mock_cc_layer_);
  EXPECT_CALL(mock_cc_layer_, SetNeedsPushProperties()).Times(0);
  loader_->SetCcLayer(&mock_cc_layer_);
}

TEST_F(NativeLoaderTest, SetCcLayer_OverlayInfinityType) {
  auto* embed = To<HTMLEmbedElement>(GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kTypeAttr, AtomicString("native/overlay-infinity"));
  loader_->SetCcLayer(&mock_cc_layer_);
}

TEST_F(NativeLoaderTest, SetCcLayer_StandardOverlayType) {
  auto* embed = To<HTMLEmbedElement>(GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kTypeAttr, AtomicString("native/overlay"));
  loader_->SetCcLayer(&mock_cc_layer_);
}

TEST_F(NativeLoaderTest, SetCcLayer_NonOverlayType) {
  auto* embed = To<HTMLEmbedElement>(GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kTypeAttr, AtomicString("native/normal"));
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlayInfinity(_)).Times(0);
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlay(_)).Times(0);
  loader_->SetCcLayer(&mock_cc_layer_);
}

TEST_F(NativeLoaderTest, ClearNativeResource) {
  loader_->SetCcLayer(&mock_cc_layer_);
  ClearNativeResource();
  EXPECT_EQ(loader_->GetWebNativeBridge(), nullptr);
}

TEST_F(NativeLoaderTest, CleanupVisibilityForRemovedLayer_Enabled) {
  loader_->CleanupVisibilityForRemovedLayer(true);
}

TEST_F(NativeLoaderTest, NotifyVisibilityChange_NoEmbedId) {
  loader_->NotifyVisibilityChange(true);
}

TEST_F(NativeLoaderTest, SetNativeEmbedOverlayInfinity_WithCcLayer) {
  loader_->SetCcLayer(&mock_cc_layer_);
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlayInfinity(true));
  loader_->SetNativeEmbedOverlayInfinity(true);
}

TEST_F(NativeLoaderTest, SetNativeEmbedOverlay_WithCcLayer) {
  loader_->SetCcLayer(&mock_cc_layer_);
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlay(true));
  loader_->SetNativeEmbedOverlay(true);
}

TEST_F(NativeLoaderTest, ResetMojoState) {
  AddNativeBridgeObserverAndPassReceiver();
  ResetMojoState();
}

TEST_F(NativeLoaderTest, ContextDestroyed) {
  ContextDestroyed();
}

TEST_F(NativeLoaderTest, GetNativeBridgeHostRemote) {
  GetNativeBridgeHostRemote();
}

TEST_F(NativeLoaderTest, ReportFirstPaintTime) {
  viz::FrameTimingDetails frame_timing_details;
  ReportFirstPaintTime(frame_timing_details);
}

TEST_F(NativeLoaderTest, ProcessParamChanges001) {
  Vector<ParamChangeInfo> param_changes;
  param_changes.push_back(ParamChangeInfo(ParamChangeInfo::Status::kAdd,
                                          AtomicString("test"),
                                          AtomicString("test"),
                                          AtomicString("test")));
  param_changes.push_back(ParamChangeInfo(ParamChangeInfo::Status::kUpdate,
                                          AtomicString("test"),
                                          AtomicString("test"),
                                          AtomicString("test")));
  param_changes.push_back(ParamChangeInfo(ParamChangeInfo::Status::kDelete,
                                          AtomicString("test"),
                                          AtomicString("test"),
                                          AtomicString("test")));
  loader_->ProcessParamChanges(param_changes);
}

TEST_F(NativeLoaderTest, ProcessParamChanges002) {
  Vector<ParamChangeInfo> param_changes;
  param_changes.push_back(ParamChangeInfo(ParamChangeInfo::Status::kAdd,
                                          AtomicString("test"),
                                          AtomicString("test"),
                                          AtomicString("test")));
  param_changes.push_back(ParamChangeInfo(ParamChangeInfo::Status::kUpdate,
                                          AtomicString("test"),
                                          AtomicString("test"),
                                          AtomicString("test")));
  param_changes.push_back(ParamChangeInfo(ParamChangeInfo::Status::kDelete,
                                          AtomicString("test"),
                                          AtomicString("test"),
                                          AtomicString("test")));
  SetParamUpdateTaskPending(true);
  loader_->ProcessParamChanges(param_changes);
}

TEST_F(NativeLoaderTest, ProcessPendingParamChanges001) {
  SetNativeEmbedId(-1);
  loader_->ProcessPendingParamChanges();
}

TEST_F(NativeLoaderTest, ProcessPendingParamChanges002) {
  SetNativeEmbedId(1);
  loader_->ProcessPendingParamChanges();
}

TEST_F(NativeLoaderTest, SetStretchContentToFillBounds) {
  loader_->SetStretchContentToFillBounds(false);
  bool result = loader_->GetStretchContentToFillBounds();
  EXPECT_FALSE(result);
}

TEST_F(NativeLoaderTest, NativeLoaderTest_001) {
  loader_->ScheduleLoadResource();
}

TEST_F(NativeLoaderTest, NativeLoaderTest_002) {
  loader_->current_plugin_element()->remove();
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_EQ(result, input_rect);
}

TEST_F(NativeLoaderTest, NativeLoaderTest_003) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

TEST_F(NativeLoaderTest, NativeLoaderTest_004) {
  loader_->SetCcLayer(&mock_cc_layer_);
  SetFirstUpdateVisibility(true);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

TEST_F(NativeLoaderTest, NativeLoaderTest_005) {
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

TEST_F(NativeLoaderTest, NativeLoaderTest_006) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnLayerRectChange(gfx::Rect(10, 10, 100, 100));
}

TEST_F(NativeLoaderTest, NativeLoaderTest_007) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
  loader_->OnLayerRectChange(gfx::Rect(10, 10, 100, 100));
}

TEST_F(NativeLoaderTest, NativeLoaderTest_008) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
  loader_->OnDestroyNativeSurface();
}

TEST_F(NativeLoaderTest, NativeLoaderTest_009) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnDestroyNativeSurface();
}

TEST_F(NativeLoaderTest, NativeLoaderTest_010) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->Repaint();
}

TEST_F(NativeLoaderTest, NativeLoaderTest_011) {
  loader_->Repaint();
}

TEST_F(NativeLoaderTest, NativeLoaderTest_012) {
  loader_->SetCcLayer(&mock_cc_layer_);
  EXPECT_CALL(mock_cc_layer_, SetNeedsPushProperties()).Times(0);
  loader_->SetCcLayer(&mock_cc_layer_);
}

TEST_F(NativeLoaderTest, NativeLoaderTest_013) {
  auto* embed = To<HTMLEmbedElement>(GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kTypeAttr, AtomicString("native/overlay-infinity"));
  loader_->SetCcLayer(&mock_cc_layer_);
}

TEST_F(NativeLoaderTest, NativeLoaderTest_014) {
  auto* embed = To<HTMLEmbedElement>(GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kTypeAttr, AtomicString("native/overlay"));
  loader_->SetCcLayer(&mock_cc_layer_);
}

TEST_F(NativeLoaderTest, NativeLoaderTest_015) {
  auto* embed = To<HTMLEmbedElement>(GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kTypeAttr, AtomicString("native/normal"));
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlayInfinity(_)).Times(0);
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlay(_)).Times(0);
  loader_->SetCcLayer(&mock_cc_layer_);
}

TEST_F(NativeLoaderTest, NativeLoaderTest_016) {
  loader_->SetCcLayer(&mock_cc_layer_);
  ClearNativeResource();
  EXPECT_EQ(loader_->GetWebNativeBridge(), nullptr);
}

TEST_F(NativeLoaderTest, NativeLoaderTest_017) {
  loader_->CleanupVisibilityForRemovedLayer(true);
}

TEST_F(NativeLoaderTest, NativeLoaderTest_018) {
  loader_->NotifyVisibilityChange(true);
}

TEST_F(NativeLoaderTest, NativeLoaderTest_019) {
  loader_->SetCcLayer(&mock_cc_layer_);
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlayInfinity(true));
  loader_->SetNativeEmbedOverlayInfinity(true);
}

TEST_F(NativeLoaderTest, NativeLoaderTest_020) {
  loader_->SetCcLayer(&mock_cc_layer_);
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlay(true));
  loader_->SetNativeEmbedOverlay(true);
}

TEST_F(NativeLoaderTest, NativeLoaderTest_021) {
  AddNativeBridgeObserverAndPassReceiver();
  ResetMojoState();
}

TEST_F(NativeLoaderTest, NativeLoaderTest_022) {
  ContextDestroyed();
}

TEST_F(NativeLoaderTest, NativeLoaderTest_023) {
  GetNativeBridgeHostRemote();
}

TEST_F(NativeLoaderTest, NativeLoaderTest_024) {
  viz::FrameTimingDetails frame_timing_details;
  ReportFirstPaintTime(frame_timing_details);
}

TEST_F(NativeLoaderTest, NativeLoaderTest_025) {
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_FALSE(result.IsEmpty());
}

TEST_F(NativeLoaderTest, LoadResource_WithValidFrame1) {
  loader_->ScheduleLoadResource();
}
 
TEST_F(NativeLoaderTest, TransformRect_WithLayoutObject1) {
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_FALSE(result.IsEmpty());
}
 
TEST_F(NativeLoaderTest, TransformRect_WithoutLayoutObject1) {
  loader_->current_plugin_element()->remove();
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_EQ(result, input_rect);
}
 
TEST_F(NativeLoaderTest, OnCreateNativeSurface_WithCcLayer1) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}
 
TEST_F(NativeLoaderTest, OnCreateNativeSurface_WithCcLayer002) {
  loader_->SetCcLayer(&mock_cc_layer_);
  SetFirstUpdateVisibility(true);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}
 
TEST_F(NativeLoaderTest, OnCreateNativeSurface_NoCcLayer1) {
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}
 
TEST_F(NativeLoaderTest, OnLayerRectChange_NoObservers1) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnLayerRectChange(gfx::Rect(10, 10, 100, 100));
}
 
TEST_F(NativeLoaderTest, OnLayerRectChange_WithObservers1) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
  loader_->OnLayerRectChange(gfx::Rect(10, 10, 100, 100));
}
 
TEST_F(NativeLoaderTest, OnDestroyNativeSurface_WithObservers1) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
  loader_->OnDestroyNativeSurface();
}
 
TEST_F(NativeLoaderTest, OnDestroyNativeSurface_NoObservers1) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnDestroyNativeSurface();
}
 
TEST_F(NativeLoaderTest, Repaint_WithCcLayer1) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->Repaint();
}
 
TEST_F(NativeLoaderTest, Repaint_NoCcLayer1) {
  loader_->Repaint();
}
 
TEST_F(NativeLoaderTest, SetCcLayer_SameLayer1) {
  loader_->SetCcLayer(&mock_cc_layer_);
  EXPECT_CALL(mock_cc_layer_, SetNeedsPushProperties()).Times(0);
  loader_->SetCcLayer(&mock_cc_layer_);
}
 
TEST_F(NativeLoaderTest, SetCcLayer_OverlayInfinityType1) {
  auto* embed = To<HTMLEmbedElement>(GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kTypeAttr, AtomicString("native/overlay-infinity"));
  loader_->SetCcLayer(&mock_cc_layer_);
}
 
TEST_F(NativeLoaderTest, SetCcLayer_StandardOverlayType1) {
  auto* embed = To<HTMLEmbedElement>(GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kTypeAttr, AtomicString("native/overlay"));
  loader_->SetCcLayer(&mock_cc_layer_);
}
 
TEST_F(NativeLoaderTest, SetCcLayer_NonOverlayType1) {
  auto* embed = To<HTMLEmbedElement>(GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kTypeAttr, AtomicString("native/normal"));
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlayInfinity(_)).Times(0);
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlay(_)).Times(0);
  loader_->SetCcLayer(&mock_cc_layer_);
}
 
TEST_F(NativeLoaderTest, ClearNativeResource1) {
  loader_->SetCcLayer(&mock_cc_layer_);
  ClearNativeResource();
  EXPECT_EQ(loader_->GetWebNativeBridge(), nullptr);
}
 
TEST_F(NativeLoaderTest, CleanupVisibilityForRemovedLayer_Enabled1) {
  loader_->CleanupVisibilityForRemovedLayer(true);
}
 
TEST_F(NativeLoaderTest, NotifyVisibilityChange_NoEmbedId1) {
  loader_->NotifyVisibilityChange(true);
}
 
TEST_F(NativeLoaderTest, SetNativeEmbedOverlayInfinity_WithCcLayer1) {
  loader_->SetCcLayer(&mock_cc_layer_);
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlayInfinity(true));
  loader_->SetNativeEmbedOverlayInfinity(true);
}
 
TEST_F(NativeLoaderTest, SetNativeEmbedOverlay_WithCcLayer1) {
  loader_->SetCcLayer(&mock_cc_layer_);
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlay(true));
  loader_->SetNativeEmbedOverlay(true);
}
 
TEST_F(NativeLoaderTest, ResetMojoState1) {
  AddNativeBridgeObserverAndPassReceiver();
  ResetMojoState();
}
 
TEST_F(NativeLoaderTest, ContextDestroyed1) {
  ContextDestroyed();
}
 
TEST_F(NativeLoaderTest, GetNativeBridgeHostRemote1) {
  GetNativeBridgeHostRemote();
}
 
TEST_F(NativeLoaderTest, ReportFirstPaintTime1) {
  viz::FrameTimingDetails frame_timing_details;
  ReportFirstPaintTime(frame_timing_details);
}
 
TEST_F(NativeLoaderTest, ProcessParamChanges0001) {
  Vector<ParamChangeInfo> param_changes;
  param_changes.push_back(ParamChangeInfo(ParamChangeInfo::Status::kAdd,
                                          AtomicString("test"),
                                          AtomicString("test"),
                                          AtomicString("test")));
  param_changes.push_back(ParamChangeInfo(ParamChangeInfo::Status::kUpdate,
                                          AtomicString("test"),
                                          AtomicString("test"),
                                          AtomicString("test")));
  param_changes.push_back(ParamChangeInfo(ParamChangeInfo::Status::kDelete,
                                          AtomicString("test"),
                                          AtomicString("test"),
                                          AtomicString("test")));
  loader_->ProcessParamChanges(param_changes);
}
 
TEST_F(NativeLoaderTest, ProcessParamChanges0002) {
  Vector<ParamChangeInfo> param_changes;
  param_changes.push_back(ParamChangeInfo(ParamChangeInfo::Status::kAdd,
                                          AtomicString("test"),
                                          AtomicString("test"),
                                          AtomicString("test")));
  param_changes.push_back(ParamChangeInfo(ParamChangeInfo::Status::kUpdate,
                                          AtomicString("test"),
                                          AtomicString("test"),
                                          AtomicString("test")));
  param_changes.push_back(ParamChangeInfo(ParamChangeInfo::Status::kDelete,
                                          AtomicString("test"),
                                          AtomicString("test"),
                                          AtomicString("test")));
  SetParamUpdateTaskPending(true);
  loader_->ProcessParamChanges(param_changes);
}
 
TEST_F(NativeLoaderTest, ProcessPendingParamChanges0001) {
  SetNativeEmbedId(-1);
  loader_->ProcessPendingParamChanges();
}
 
TEST_F(NativeLoaderTest, ProcessPendingParamChanges0002) {
  SetNativeEmbedId(1);
  loader_->ProcessPendingParamChanges();
}
 
TEST_F(NativeLoaderTest, SetStretchContentToFillBounds1) {
  loader_->SetStretchContentToFillBounds(false);
  bool result = loader_->GetStretchContentToFillBounds();
  EXPECT_FALSE(result);
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0001) {
  loader_->ScheduleLoadResource();
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0002) {
  loader_->current_plugin_element()->remove();
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_EQ(result, input_rect);
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0003) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0004) {
  loader_->SetCcLayer(&mock_cc_layer_);
  SetFirstUpdateVisibility(true);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0005) {
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0006) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnLayerRectChange(gfx::Rect(10, 10, 100, 100));
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0007) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
  loader_->OnLayerRectChange(gfx::Rect(10, 10, 100, 100));
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0008) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
  loader_->OnDestroyNativeSurface();
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0009) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnDestroyNativeSurface();
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0010) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->Repaint();
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0011) {
  loader_->Repaint();
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0012) {
  loader_->SetCcLayer(&mock_cc_layer_);
  EXPECT_CALL(mock_cc_layer_, SetNeedsPushProperties()).Times(0);
  loader_->SetCcLayer(&mock_cc_layer_);
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0013) {
  auto* embed = To<HTMLEmbedElement>(GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kTypeAttr, AtomicString("native/overlay-infinity"));
  loader_->SetCcLayer(&mock_cc_layer_);
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0014) {
  auto* embed = To<HTMLEmbedElement>(GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kTypeAttr, AtomicString("native/overlay"));
  loader_->SetCcLayer(&mock_cc_layer_);
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0015) {
  auto* embed = To<HTMLEmbedElement>(GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kTypeAttr, AtomicString("native/normal"));
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlayInfinity(_)).Times(0);
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlay(_)).Times(0);
  loader_->SetCcLayer(&mock_cc_layer_);
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0016) {
  loader_->SetCcLayer(&mock_cc_layer_);
  ClearNativeResource();
  EXPECT_EQ(loader_->GetWebNativeBridge(), nullptr);
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0017) {
  loader_->CleanupVisibilityForRemovedLayer(true);
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0018) {
  loader_->NotifyVisibilityChange(true);
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0019) {
  loader_->SetCcLayer(&mock_cc_layer_);
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlayInfinity(true));
  loader_->SetNativeEmbedOverlayInfinity(true);
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0020) {
  loader_->SetCcLayer(&mock_cc_layer_);
  EXPECT_CALL(mock_cc_layer_, SetNativeEmbedOverlay(true));
  loader_->SetNativeEmbedOverlay(true);
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0021) {
  AddNativeBridgeObserverAndPassReceiver();
  ResetMojoState();
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0022) {
  ContextDestroyed();
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0023) {
  GetNativeBridgeHostRemote();
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0024) {
  viz::FrameTimingDetails frame_timing_details;
  ReportFirstPaintTime(frame_timing_details);
}
 
TEST_F(NativeLoaderTest, NativeLoaderTest_0025) {
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_FALSE(result.IsEmpty());
}
 
TEST_F(NativeLoaderTest, CcLayer) {
  loader_->SetCcLayer(&mock_cc_layer_);
  cc::Layer* layer = loader_->CcLayer();
  EXPECT_EQ(layer, &mock_cc_layer_);
}
 
TEST_F(NativeLoaderTest, CcLayer_Null) {
  cc::Layer* layer = loader_->CcLayer();
  EXPECT_EQ(layer, nullptr);
}
 
TEST_F(NativeLoaderTest, SetStretchContentToFillBounds_True) {
  loader_->SetStretchContentToFillBounds(true);
  bool result = loader_->GetStretchContentToFillBounds();
  EXPECT_TRUE(result);
}
 
TEST_F(NativeLoaderTest, Dispose) {
  loader_->Dispose();
  EXPECT_EQ(loader_->GetWebNativeBridge(), nullptr);
}
 
TEST_F(NativeLoaderTest, GetNativeEmbedId) {
  int embed_id = loader_->GetNativeEmbedId();
  EXPECT_EQ(embed_id, -1);
}
 
TEST_F(NativeLoaderTest, OnLayerRectVisibilityChange) {
  loader_->OnLayerRectVisibilityChange(true);
}
 
TEST_F(NativeLoaderTest, SetStretchContentToFillBounds_False) {
  loader_->SetStretchContentToFillBounds(false);
  bool result = loader_->GetStretchContentToFillBounds();
  EXPECT_FALSE(result);
}

TEST_F(NativeLoaderTest, Repaint_WithLayoutObject) {
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->Repaint();
}

TEST_F(NativeLoaderTest, SetCcLayer_WithLayoutObject) {
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  loader_->SetCcLayer(&mock_cc_layer_);
}

TEST_F(NativeLoaderTest, OnCreateNativeSurface_NoTypeNoId) {
  auto* embed = To<HTMLEmbedElement>(
      GetDocument().getElementById(AtomicString("test-plugin")));
  embed->removeAttribute(html_names::kTypeAttr);
  embed->removeAttribute(html_names::kIdAttr);
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

TEST_F(NativeLoaderTest, OnCreateNativeSurface_WithSrc) {
  auto* embed = To<HTMLEmbedElement>(
      GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kSrcAttr, AtomicString("native/test.src"));
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

TEST_F(NativeLoaderTest, TransformRect_FlagOff_WithLayoutObject) {
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_FALSE(result.IsEmpty());
}

TEST_F(NativeLoaderTest, TransformRect_FlagOff_WithoutLayoutObject) {
  loader_->current_plugin_element()->remove();
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_EQ(result, input_rect);
}

TEST_F(NativeLoaderTest, TransformRect_FlagOn_SettingEnabled) {
  GetFrame().GetSettings()->SetTransformRotateAndSkewEnabled(true);
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_FALSE(result.IsEmpty());
}

TEST_F(NativeLoaderTest, TransformRect_FlagOn_WithNativeType) {
  GetFrame().GetSettings()->RegisterNativeEmbedRule("test", "test");
  auto* embed = To<HTMLEmbedElement>(
      GetDocument().getElementById(AtomicString("test-plugin")));
  embed->SetServiceType("test/native");
  GetFrame().GetSettings()->SetTransformRotateAndSkewEnabled(true);
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_FALSE(result.IsEmpty());
}

TEST_F(NativeLoaderTest, TransformRect_FlagOn_WithNativeType_RectSize) {
  GetFrame().GetSettings()->RegisterNativeEmbedRule("test", "test");
  auto* embed = To<HTMLEmbedElement>(
      GetDocument().getElementById(AtomicString("test-plugin")));
  embed->SetServiceType("test/native");
  GetFrame().GetSettings()->SetTransformRotateAndSkewEnabled(true);
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(0, 0, 200, 150);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_EQ(result.width(), 200);
  EXPECT_EQ(result.height(), 150);
}

TEST_F(NativeLoaderTest, TransformRect_FlagOn_SettingDisabled_WithNativeType) {
  GetFrame().GetSettings()->RegisterNativeEmbedRule("test", "test");
  auto* embed = To<HTMLEmbedElement>(
      GetDocument().getElementById(AtomicString("test-plugin")));
  embed->SetServiceType("test/native");
  GetFrame().GetSettings()->SetTransformRotateAndSkewEnabled(false);
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_FALSE(result.IsEmpty());
}

TEST_F(NativeLoaderTest, TransformRect_FlagOn_EmbedDisabled_WithNativeType) {
  GetFrame().GetSettings()->RegisterNativeEmbedRule("test", "test");
  auto* embed = To<HTMLEmbedElement>(
      GetDocument().getElementById(AtomicString("test-plugin")));
  embed->SetServiceType("test/native");
  GetFrame().GetSettings()->SetTransformRotateAndSkewEnabled(true);
  GetFrame().GetSettings()->SetNativeEmbedModeEnabled(false);
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(10, 10, 100, 100);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_FALSE(result.IsEmpty());
}

TEST_F(NativeLoaderTest, TransformRect_ZeroSizeRect) {
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(0, 0, 0, 0);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_TRUE(result.IsEmpty());
}

TEST_F(NativeLoaderTest, TransformRect_LargeRect) {
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(0, 0, 10000, 10000);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_FALSE(result.IsEmpty());
}

// Covers RotateAndSkew path of TransformRect: an element with a CSS rotate
// transform yields a LocalToAbsoluteTransform that is not scale/translation,
// so the ComputeTransform2dScaleComponents branch is taken.
TEST_F(NativeLoaderTest, TransformRect_FlagOn_RotateTransform) {
  auto* embed = To<HTMLEmbedElement>(
      GetDocument().getElementById(AtomicString("test-plugin")));
  embed->setAttribute(html_names::kStyleAttr,
                      AtomicString("transform: rotate(45deg)"));
  Settings* settings = GetDocument().GetSettings();
  settings->RegisterNativeEmbedRule("embed", "service_prefix");
  plugin_element->SetServiceType("service_prefix.match");
  settings->SetNativeEmbedModeEnabled(true);
  settings->SetTransformRotateAndSkewEnabled(true);
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(10, 10, 100, 50);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_FALSE(result.IsEmpty());
}

// Covers the false side of the RotateAndSkew guard: the flag is enabled but
// the transform stays scale/translation (native_loader.cc:172 false).
TEST_F(NativeLoaderTest, TransformRect_FlagOn_ScaleOnly) {
  Settings* settings = GetDocument().GetSettings();
  settings->RegisterNativeEmbedRule("embed", "service_prefix");
  plugin_element->SetServiceType("service_prefix.match");
  settings->SetNativeEmbedModeEnabled(true);
  settings->SetTransformRotateAndSkewEnabled(true);
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(10, 10, 100, 50);
  TransformRect(input_rect);
}

// Covers OnCreateNativeSurface's fast path: when the cc layer has already
// been updated (cc_layer_update_ == true) and the cached bounding rect is
// non-empty, the layout update + PixelSnappedBoundingBox branch is skipped.
TEST_F(NativeLoaderTest, OnCreateNativeSurface_LayerAlreadyUpdated) {
  // No observer is registered: the observer remote created by
  // AddNativeBridgeObserverAndPassReceiver() is a pending associated endpoint
  // that cannot be messaged from a unit test (CHECK in SendMessage), so the
  // notification loop must stay empty.
  loader_->SetCcLayer(&mock_cc_layer_);
  SetCcLayerUpdated(true);
  SetBoundingRect(gfx::Rect(10, 20, 300, 200));
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

// Covers OnCreateNativeSurface's early return when no cc layer has been set
// (native_loader.cc:189 true branch).
TEST_F(NativeLoaderTest, OnCreateNativeSurface_NoCcLayer_EarlyReturn) {
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

// Covers OnCreateNativeSurface's fresh-layout path: cc_layer_ is set but
// cc_layer_update_ is still false, so the layout update branch
// (native_loader.cc:193 true) is taken.
TEST_F(NativeLoaderTest, OnCreateNativeSurface_FreshLayoutUpdate) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

// Covers the first operand of OnCreateNativeSurface's guard
// (native_loader.cc:189 true): the observer remote set is missing even though
// a cc layer exists.
TEST_F(NativeLoaderTest, OnCreateNativeSurface_NoObserverRemote_EarlyReturn) {
  loader_->SetCcLayer(&mock_cc_layer_);
  ClearObserverRemoteSet();
  loader_->OnCreateNativeSurface(123, base::DoNothing());
  ResetMojoState();
}

// Covers the second operand of the layout-update guard
// (native_loader.cc:193 true): cc_layer_update_ is already true but the
// bounding rect is still empty.
TEST_F(NativeLoaderTest, OnCreateNativeSurface_CcLayerUpdated_EmptyBoundingRect) {
  loader_->SetCcLayer(&mock_cc_layer_);
  SetCcLayerUpdated(true);
  SetBoundingRect(gfx::Rect());
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

// Covers the null-callback branch of OnCreateNativeSurface
// (native_loader.cc:228 false).
TEST_F(NativeLoaderTest, OnCreateNativeSurface_NullRectChangeCB) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->OnCreateNativeSurface(123, WebNativeClient::RectChangeCB());
}

// Covers OnCreateNativeSurface's pending-param flush branch
// (native_loader.cc:251 true).
TEST_F(NativeLoaderTest, OnCreateNativeSurface_WithPendingParamChanges) {
  loader_->SetCcLayer(&mock_cc_layer_);
  SetNativeEmbedId(123);
  AddPendingParamChange("test-param");
  loader_->OnCreateNativeSurface(123, base::DoNothing());
}

// Covers OnLayerRectChange's missing-observer-set early return
// (native_loader.cc:262 true).
TEST_F(NativeLoaderTest, OnLayerRectChange_NoObserverRemoteSet) {
  loader_->SetCcLayer(&mock_cc_layer_);
  SetBoundingRect(gfx::Rect(1, 1, 2, 2));
  ClearObserverRemoteSet();
  loader_->OnLayerRectChange(gfx::Rect(10, 10, 100, 100));
  ResetMojoState();
}

// Covers OnLayerRectChange's bridge-update branch (native_loader.cc:288 true).
TEST_F(NativeLoaderTest, OnLayerRectChange_WithBridge) {
  loader_->SetCcLayer(&mock_cc_layer_);
  SetWebNativeBridge(std::make_unique<MockWebNativeBridge>());
  SetBoundingRect(gfx::Rect(1, 1, 2, 2));
  loader_->OnLayerRectChange(gfx::Rect(10, 10, 100, 100));
}

// Covers OnDestroyNativeSurface's missing-observer-set early return
// (native_loader.cc:296 true).
TEST_F(NativeLoaderTest, OnDestroyNativeSurface_NoObserverRemoteSet) {
  ClearObserverRemoteSet();
  loader_->OnDestroyNativeSurface();
  ResetMojoState();
}

// Covers ClearNativeResource with a live bridge and a layout object
// (native_loader.cc:359 true, 364 true).
TEST_F(NativeLoaderTest, ClearNativeResource_WithBridgeAndLayoutObject) {
  SetWebNativeBridge(std::make_unique<MockWebNativeBridge>());
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  ClearNativeResource();
}

// Covers the false branches of the overlay setters (native_loader.cc:445/454).
TEST_F(NativeLoaderTest, SetNativeEmbedOverlayInfinity_False) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->SetNativeEmbedOverlayInfinity(false);
}

TEST_F(NativeLoaderTest, SetNativeEmbedOverlay_False) {
  loader_->SetCcLayer(&mock_cc_layer_);
  loader_->SetNativeEmbedOverlay(false);
}

// Covers SetStretchContentToFillBounds' bridge-forwarding branch
// (native_loader.cc:463 true).
TEST_F(NativeLoaderTest, SetStretchContentToFillBounds_WithBridge) {
  SetWebNativeBridge(std::make_unique<MockWebNativeBridge>());
  loader_->SetStretchContentToFillBounds(false);
}

// Covers ProcessParamChanges' null-string fields and the switch's no-match
// branch (native_loader.cc:477/488/489/490).
TEST_F(NativeLoaderTest, ProcessParamChanges_NullFields) {
  SetParamUpdateTaskPending(true);
  Vector<ParamChangeInfo> changes;
  changes.emplace_back(ParamChangeInfo::Status::kAdd, AtomicString(),
                       AtomicString(), AtomicString());
  changes.emplace_back(static_cast<ParamChangeInfo::Status>(99),
                       AtomicString("id"), AtomicString("name"),
                       AtomicString("value"));
  ProcessParamChanges(changes);
}

// Covers ProcessParamChanges' null-plugin-element branch
// (native_loader.cc:498 false).
TEST_F(NativeLoaderTest, ProcessParamChanges_NullPluginElement) {
  HTMLPlugInElement* saved = plugin_element;
  SetPluginElementNull();
  Vector<ParamChangeInfo> changes;
  changes.emplace_back(ParamChangeInfo::Status::kAdd, AtomicString("id"),
                       AtomicString("name"), AtomicString("value"));
  ProcessParamChanges(changes);
  RestorePluginElement(saved);
}

// Covers ProcessPendingParamChanges' null-plugin-element branch
// (native_loader.cc:518 true).
TEST_F(NativeLoaderTest, ProcessPendingParamChanges_NullPluginElement) {
  HTMLPlugInElement* saved = plugin_element;
  SetNativeEmbedId(123);
  AddPendingParamChange("test-param");
  SetPluginElementNull();
  loader_->ProcessPendingParamChanges();
  RestorePluginElement(saved);
}

// Covers ProcessPendingParamChanges' null-id-attribute branch
// (native_loader.cc:527 false).
TEST_F(NativeLoaderTest, ProcessPendingParamChanges_NullIdAttribute) {
  plugin_element->removeAttribute(html_names::kIdAttr);
  SetNativeEmbedId(123);
  AddPendingParamChange("test-param");
  loader_->ProcessPendingParamChanges();
}

// Covers CleanupVisibilityForRemovedLayer's enabled branch
// (native_loader.cc:424 false).
TEST_F(NativeLoaderTest, CleanupVisibilityForRemovedLayer_CssDisplayEnabled) {
  Settings* settings = GetDocument().GetSettings();
  settings->RegisterNativeEmbedRule("embed", "service_prefix");
  plugin_element->SetServiceType("service_prefix.match");
  settings->SetNativeEmbedModeEnabled(true);
  settings->SetCSSDisplayChangeEnabled(true);
  loader_->CleanupVisibilityForRemovedLayer(true);
}

// Covers the already-bound branch of GetNativeBridgeHostRemote
// (native_loader.cc:392 false).
TEST_F(NativeLoaderTest, GetNativeBridgeHostRemote_Twice) {
  GetNativeBridgeHostRemote();
  GetNativeBridgeHostRemote();
}

// Covers ProcessPendingParamChanges' main path: valid native_embed_id_,
// non-empty pending_param_changes_ and a live plugin element.
TEST_F(NativeLoaderTest, ProcessPendingParamChanges_WithData) {
  // No observer registration: the remote from
  // AddNativeBridgeObserverAndPassReceiver() is a pending associated endpoint
  // that cannot be messaged from a unit test (CHECK in SendMessage). The
  // constructor's ResetMojoState() keeps the observer set non-null, so the
  // method body still runs with an empty notification loop.
  SetNativeEmbedId(123);
  SetParamUpdateTaskPending(true);
  AddPendingParamChange("test-param");
  loader_->ProcessPendingParamChanges();
}

// AttachToNewFrame has no dedicated test yet; it resets the mojo state and
// schedules a resource load for the (possibly new) frame.
TEST_F(NativeLoaderTest, AttachToNewFrame) {
  AttachLoaderToNewFrame();
}

// Covers SetCcLayer's overlay-type branches (lines ~347/~349): the flags come
// from HTMLPlugInElementUtils state (set via SetNativeEmbedOverlay[Infinity]),
// not from the type attribute, so the existing type-attribute-based tests
// never made them true. Also exercises the second SetCcLayer call on a
// different layer.
TEST_F(NativeLoaderTest, SetCcLayer_OverlayFlagsActive) {
  NativeLoaderMockCcLayer second_layer;
  loader_->SetCcLayer(&mock_cc_layer_);
  plugin_element->Utils()->SetNativeEmbedOverlay(true);
  loader_->SetCcLayer(&second_layer);
  plugin_element->Utils()->SetNativeEmbedOverlayInfinity(true);
  loader_->SetCcLayer(&mock_cc_layer_);
}

// Covers OnCreateNativeSurface's non-empty param list branch (line ~237):
// ParamList() is only implemented by HTMLObjectElement (it walks child
// <param> elements), so the branch needs an <object> with a <param> child.
TEST_F(NativeLoaderTest, OnCreateNativeSurface_WithParamChild) {
  auto* object_element = MakeGarbageCollected<HTMLObjectElement>(
      GetDocument(), CreateElementFlags());
  object_element->setAttribute(html_names::kTypeAttr,
                               AtomicString("test/native"));
  auto* param = MakeGarbageCollected<HTMLParamElement>(GetDocument());
  param->setAttribute(html_names::kNameAttr, AtomicString("test-name"));
  param->setAttribute(html_names::kValueAttr, AtomicString("test-value"));
  object_element->appendChild(param);
  GetDocument().body()->appendChild(object_element);

  Persistent<HTMLNativeLoader> object_loader =
      MakeGarbageCollected<HTMLNativeLoader>(object_element);
  object_loader->SetCcLayer(&mock_cc_layer_);
  object_loader->OnCreateNativeSurface(123, base::DoNothing());
}

// Covers OnLayerRectChange's approximately-equal early return (~261) and the
// same-size/different-origin branch (~266 false: origin-only update).
TEST_F(NativeLoaderTest, OnLayerRectChange_SameRectTwice) {
  loader_->SetCcLayer(&mock_cc_layer_);
  // Supply a non-null rect-changed callback so OnLayerRectChange's
  // bounding_rect_changed_cb_ branch (~228) is also taken.
  loader_->OnCreateNativeSurface(123, base::DoNothing());
  gfx::Rect rect(10, 10, 100, 100);
  loader_->OnLayerRectChange(rect);
  loader_->OnLayerRectChange(rect);
  // Origin-only move keeps the size, taking the else branch.
  loader_->OnLayerRectChange(gfx::Rect(50, 60, 100, 100));
}

// Covers the observer-notification loops in OnLayerRectChange (~279) and
// OnDestroyNativeSurface (~300) and ReportFirstPaintTime (~417) plus the
// no-id branch of ReportFirstPaintTime (~419) and the NotifyVisibilityChange
// observer loop (~435).
TEST_F(NativeLoaderTest, ObserverLoops_WithRegisteredObserver) {
  // No observer registration (see ProcessPendingParamChanges_WithData): the
  // constructor's ResetMojoState() keeps the observer set non-null so every
  // notification path below still executes its body, but the empty observer
  // set avoids the pending-associated-endpoint SendMessage CHECK.
  SetNativeEmbedId(123);
  loader_->SetCcLayer(&mock_cc_layer_);

  loader_->OnLayerRectChange(gfx::Rect(1, 2, 30, 40));
  loader_->OnDestroyNativeSurface();

  viz::FrameTimingDetails details;
  ReportFirstPaintTime(details);

  // Remove the id attribute and report again to hit the null-id branch.
  auto* embed = To<HTMLEmbedElement>(
      GetDocument().getElementById(AtomicString("test-plugin")));
  embed->removeAttribute(html_names::kIdAttr);
  ReportFirstPaintTime(details);

  loader_->NotifyVisibilityChange(true);
}

TEST_F(NativeLoaderTest, TransformRect_NegativeOrigin) {
  GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kTest);
  gfx::Rect input_rect(-100, -100, 200, 200);
  gfx::Rect result = TransformRect(input_rect);
  EXPECT_FALSE(result.IsEmpty());
    if (__llvm_profile_write_file) {
      __llvm_profile_write_file();
    }
}

// Coverage-instrumented builds normally flush the LLVM counters from an
// atexit handler in the profile runtime, but the test process exit path does
// not run it. A global test environment dumps the whole accumulated counter
// state once every test has finished, regardless of the order in which the
// suites run. The weak symbol is null in non-instrumented builds, making
// this a no-op.
extern "C" __attribute__((weak)) int __llvm_profile_write_file(void);
namespace {
class CoverageFlushEnvironment : public testing::Environment {
 public:
  void TearDown() override {
    if (__llvm_profile_write_file) {
      __llvm_profile_write_file();
    }
  }
};

// Static initialization runs before main(), so the environment is
// registered before RUN_ALL_TESTS() and TearDown() runs after every test.
const bool kCoverageFlushRegistered = [] {
  testing::AddGlobalTestEnvironment(new CoverageFlushEnvironment);
  return true;
}();
}  // namespace
}  // namespace blink