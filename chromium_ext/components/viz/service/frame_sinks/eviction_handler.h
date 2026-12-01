// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
#ifndef COMPONENTS_VIZ_SERVICE_FRAME_SINKS_EVICTION_HANDLER_H_
#define COMPONENTS_VIZ_SERVICE_FRAME_SINKS_EVICTION_HANDLER_H_

#include <memory>
#include <vector>
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#if BUILDFLAG(ARKWEB_EVICT_UNLOCK_FRAMES)
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "components/viz/common/resources/resource_id.h"
#include "components/viz/common/surfaces/local_surface_id.h"
#include "components/viz/common/surfaces/surface_id.h"
#include "third_party/abseil-cpp/absl/types/variant.h"

namespace viz {
class CompositorFrameSinkSupport;
class Display;

// Submits a solid color placeholder before evicting the root surface.
class EvictionHandler {
 public:
  EvictionHandler(Display* display, CompositorFrameSinkSupport* support);

  EvictionHandler(const EvictionHandler&) = delete;
  EvictionHandler& operator=(const EvictionHandler&) = delete;

  ~EvictionHandler();

  bool WillEvictSurface(const SurfaceId& surface_id);
  void MaybeFinishEvictionProcess();
  void DisplayDidDrawAndSwap();

// TODO: Reassess the old delegate callbacks if snapshot resources return.
#if 0
  // ReservedResourceDelegate:
  void ReceiveFromChild(
      const std::vector<TransferableResource>& resources) override;
  void RefResources(
      const std::vector<TransferableResource>& resources) override;
  void UnrefResources(const std::vector<ReturnedResource>& resources) override;
#endif

    LocalSurfaceId GetNextEvictLocalSurfaceId() const;
    void SetNextEvictLocalSurfaceId(LocalSurfaceId surfaceId);

 private:

  // Submits a solid color compositor frame before eviction.
  void SubmitPlaceholderContentForEviction(SurfaceId to_evict);

  // `RootCompositorFrameSinkImpl` owns `Display` and
  // `CompositorFrameSinkSupport` and outlives `EvictionHandler`.
  const raw_ptr<Display> display_;
  const raw_ptr<CompositorFrameSinkSupport> support_;

  // If we evict the root surface, we want to push an empty compositor
  // frame to it first to unref its resources. This requires a draw
  // and swap to complete to actually unref.
  LocalSurfaceId to_evict_on_next_draw_and_swap_;

// State used only by the old snapshot resource callbacks.
#if 0
  raw_ptr<ReservedResourceIdTracker> id_tracker_;

  base::flat_map<ResourceId,
                 absl::variant<scoped_refptr<gpu::ClientSharedImage>,
                               std::unique_ptr<CopyOutputResult>>>
      copy_output_results_;
#endif

  // True if we are currently doing the eviction process.
  bool in_progress_ = false;

  base::WeakPtrFactory<EvictionHandler> weak_factory_{this};
};

}  // namespace viz
#endif // ARKWEB_EVICT_UNLOCK_FRAMES
#endif  // COMPONENTS_VIZ_SERVICE_FRAME_SINKS_EVICTION_HANDLER_H_
