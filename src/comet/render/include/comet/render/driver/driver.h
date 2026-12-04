// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_DRIVER_DRIVER_H_
#define COMET_RENDER_DRIVER_DRIVER_H_

#include "comet/runtime/memory/memory_tag.h"
#include "comet/core/essentials.h"
#include "comet/platform/window/window_common.h"
#include "comet/data/light/light.h"
#include "comet/data/render/texture.h"
#include "comet/platform/window/window.h"
#include "comet/platform/window/window_common.h"
#include "comet/render/common.h"
#include "comet/render/render_proxy_record_store.h"
#include "comet/render/view.h"
#include "comet/runtime/frame/frame_packet.h"
#include "comet/runtime/memory/allocator/platform_allocator.h"

namespace comet {
namespace render {  // Rename to render >:3
struct DriverDescr {
  DriverType type{DriverType::Unknown};
  bool is_vsync{false};
  bool is_triple_buffering{false};
  bool is_sampler_anisotropy{false};
  bool is_sample_rate_shading{false};
  u8 app_major_version{0};
  u8 app_minor_version{0};
  u8 app_patch_version{0};
  AntiAliasingType anti_aliasing_type{AntiAliasingType::None};
  platform::WindowSize window_width{0};
  platform::WindowSize window_height{0};
  f32 clear_color[4]{kColorBlackRgb[0], kColorBlackRgb[1], kColorBlackRgb[2],
                     1.0f};
  schar app_name[platform::kMaxAppNameLen]{'\0'};
  usize app_name_len{0};
  const light::ShadowSettings* shadow_settings{nullptr};
  const RenderProxyRecordStore* render_proxy_record_store{nullptr};
  Array<RenderingViewDescr> rendering_view_descrs{};
};

class Driver {
 public:
  explicit Driver(const DriverDescr& descr);
  Driver(const Driver&) = delete;
  Driver(Driver&&) = delete;
  Driver& operator=(const Driver&) = delete;
  Driver& operator=(Driver&&) = delete;
  virtual ~Driver();

  void Initialize();
  void Shutdown();

  virtual void Update(frame::FramePacket* packet) = 0;

  virtual DriverType GetType() const noexcept = 0;

  bool IsInitialized() const noexcept;

  virtual platform::Window* GetWindow() = 0;
  virtual u32 GetDrawCount() const = 0;

 protected:
  virtual void OnInitialize();
  virtual void OnShutdown();

  bool is_initialized_{false};
  bool is_vsync_{false};
  bool is_triple_buffering_{false};
  AntiAliasingType anti_aliasing_type_{AntiAliasingType::None};
  bool is_sampler_anisotropy_{false};
  bool is_sample_rate_shading_{false};
  u8 app_major_version_{0};
  u8 app_minor_version_{0};
  u8 app_patch_version_{0};
  platform::WindowSize window_width_{0};
  platform::WindowSize window_height_{0};
  f32 clear_color_[4]{kColorBlackRgb[0], kColorBlackRgb[1], kColorBlackRgb[2],
                      1.0f};
  schar app_name_[platform::kMaxAppNameLen]{'\0'};
  usize app_name_len_{0};
  const light::ShadowSettings* shadow_settings_{};
  const RenderProxyRecordStore* render_proxy_record_store_{nullptr};
  memory::PlatformAllocator rendering_view_descrs_allocator_{
      memory::kEngineMemoryTagRender};
  Array<RenderingViewDescr> rendering_view_descrs_{};
};
}  // namespace render
}  // namespace comet

#endif  // COMET_RENDER_DRIVER_DRIVER_H_
