// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_DRIVER_VULKAN_VIEW_VULKAN_VIEW_H_
#define COMET_RENDER_DRIVER_VULKAN_VIEW_VULKAN_VIEW_H_

// External. ///////////////////////////////////////////////////////////////////
#include "vulkan/vulkan.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/data/render/texture.h"
#include "comet/render/common.h"
#include "comet/render/driver/vulkan/handler/vulkan_render_pass_handler.h"
#include "comet/render/driver/vulkan/type/vulkan_view.h"
#include "comet/render/driver/vulkan/vulkan_context.h"
#include "comet/render/render_handle.h"
#include "comet/render/view.h"
#include "comet/runtime/camera/camera.h"
#include "comet/runtime/frame/frame_packet.h"

namespace comet {
namespace render {
namespace vk {
struct ViewUpdate {
  frame::FramePacket* packet{nullptr};
  const camera::CameraViewData* camera_data{nullptr};
  camera::CameraKind camera_kind{camera::CameraKind::Game};
  camera::CameraFlags camera_flags{camera::kCameraFlagBitsNone};
  usize camera_index{kInvalidIndex};
  bool is_debug_draw_enabled{false};
  camera::ViewportRect viewport{};
};

struct ViewPassDescr {
  RenderTargetKind target_kind{RenderTargetKind::Swapchain};
  ViewPassFlags flags{kViewPassFlagBitsNone};

  ViewLoadOp color_load_op{ViewLoadOp::DontCare};
  ViewStoreOp color_store_op{ViewStoreOp::Store};

  ViewLoadOp depth_load_op{ViewLoadOp::DontCare};
  ViewStoreOp depth_store_op{ViewStoreOp::DontCare};

  ViewFinalColorOp final_color_op{ViewFinalColorOp::Keep};
};

struct ViewDescr {
  ViewRenderStage render_stage{ViewRenderStage::Unknown};
  RenderSize width{0};
  RenderSize height{0};
  f32 clear_color[4]{kColorBlackRgb[0], kColorBlackRgb[1], kColorBlackRgb[2],
                     1.0f};
  RenderingViewId id{kInvalidRenderingViewId};
  ViewPassDescr pass_descr{};
  const Context* context{nullptr};
  RenderPassHandler* render_pass_handler{nullptr};
};

class View {
 public:
  explicit View(const ViewDescr& descr);
  View(const View&) = delete;
  View(View&&) = delete;
  View& operator=(const View&) = delete;
  View& operator=(View&&) = delete;
  virtual ~View();

  void Initialize();
  void Destroy();

  virtual void Prepare(const ViewUpdate&);
  virtual void Begin(const ViewUpdate&);
  virtual void Draw(const ViewUpdate&);
  virtual void End(const ViewUpdate&);

  virtual void SetSize(RenderSize width, RenderSize height);

  camera::CameraFlags GetCameraFlags() const noexcept;
  void SetCameraFlags(camera::CameraFlags flags) noexcept;
  bool SupportsCamera(camera::CameraFlagBits bit) const noexcept;

  ViewRenderStage GetRenderStage() const noexcept;
  void SetRenderStage(ViewRenderStage stage) noexcept;

  RenderingViewId GetId() const noexcept;

  bool IsInitialized() const noexcept;
  bool IsSwapchainTarget() const noexcept;
  bool IsOffscreenTarget() const noexcept;
  bool IsOverlayTarget() const noexcept;

 protected:
  virtual void OnInitialize();
  virtual void OnDestroy();

  bool is_initialized_{false};
  ViewPassDescr pass_descr_{};

  camera::CameraFlags camera_flags_{camera::kCameraFlagBitsNone};

  RenderSize width_{0};
  RenderSize height_{0};

  f32 clear_color_[4]{kColorBlackRgb[0], kColorBlackRgb[1], kColorBlackRgb[2],
                      1.0f};

  RenderingViewId id_{kInvalidRenderingViewId};

  const Context* context_{nullptr};

  RenderPassHandle render_pass_handle_{};
  RenderPassHandler* render_pass_handler_{nullptr};

 private:
  ViewRenderStage render_stage_{ViewRenderStage::SceneOverlay};
};
}  // namespace vk
}  // namespace render
}  // namespace comet

#endif  // COMET_RENDER_DRIVER_VULKAN_VIEW_VULKAN_VIEW_H_
