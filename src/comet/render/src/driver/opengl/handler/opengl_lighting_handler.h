// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_DRIVER_OPENGL_HANDLER_OPENGL_LIGHTING_HANDLER_H_
#define COMET_RENDER_DRIVER_OPENGL_HANDLER_OPENGL_LIGHTING_HANDLER_H_

// External. ///////////////////////////////////////////////////////////////////
#include "glad/glad.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/runtime/light/light_handle.h"
#include "comet/core/essentials.h"
#include "comet/runtime/frame/frame_packet.h"
#include "comet/runtime/memory/allocator/free_list_allocator.h"
#include "comet/runtime/memory/allocator/platform_allocator.h"
#include "comet/core/memory/memory.h"
#include "comet/runtime/memory/memory_tag.h"
#include "comet/core/container/array.h"
#include "comet/core/math/matrix.h"
#include "comet/render/driver/opengl/handler/opengl_handler.h"
#include "comet/render/driver/opengl/handler/opengl_sampler_handler.h"
#include "comet/render/driver/opengl/handler/opengl_texture_handler.h"
#include "comet/render/driver/opengl/type/opengl_frame.h"
#include "comet/render/driver/opengl/type/opengl_light.h"
#include "comet/render/driver/opengl/type/opengl_shadow.h"
#include "comet/render/driver/opengl/type/opengl_storage.h"
#include "comet/render/driver/opengl/type/opengl_texture.h"
#include "comet/render/driver/opengl/type/opengl_texture_map.h"
#include "comet/runtime/camera/camera.h"
#include "comet/data/light/light.h"

namespace comet {
namespace render {
namespace gl {
struct LightGpuData {
  GlNativeStorageHandle ssbo_lights_native_handle{
      kInvalidGlNativeStorageHandle};
  GLsizeiptr ssbo_lights_size{0};
};

struct ShadowGpuData {
  GlNativeStorageHandle ssbo_shadow_data_native_handle{
      kInvalidGlNativeStorageHandle};
  GLsizeiptr ssbo_shadow_data_size{0};
};

struct LightingHandlerDescr : HandlerDescr {
  const light::ShadowSettings* shadow_settings{nullptr};
  TextureHandler* texture_handler{nullptr};
  SamplerHandler* sampler_handler{nullptr};
};

class LightingHandler : public Handler {
 public:
  LightingHandler() = delete;
  explicit LightingHandler(const LightingHandlerDescr& descr);
  LightingHandler(const LightingHandler&) = delete;
  LightingHandler(LightingHandler&&) = delete;
  LightingHandler& operator=(const LightingHandler&) = delete;
  LightingHandler& operator=(LightingHandler&&) = delete;
  ~LightingHandler() override = default;

  void Update(const frame::FramePacket* packet);

  const LightProxy* Get(light::LightHandle handle) const;
  const LightProxy* TryGetLight(light::LightHandle handle) const noexcept;

  u32 GetLightCount() const noexcept;
  LightGpuData GetLightGpuData(FrameInFlightIndex frame_index) const noexcept;
  ShadowGpuData GetShadowGpuData(FrameInFlightIndex frame_index) const noexcept;

  const frame::FrameArray<ShadowRenderJob>* GetRenderJobs() const noexcept;
  const TextureMap* GetShadowArrayTextureMap() const noexcept;
  GlNativeTextureHandle GetShadowArrayTextureHandle() const noexcept;
  GLenum GetShadowArrayFormat() const noexcept;

 protected:
  void OnInitialize() override;
  void OnShutdown() override;

 private:
  static inline constexpr usize kDefaultLightCount_{128};
  static inline constexpr u32 kMaxShadowCascades_{4};

  void AddLights(const frame::AddedLights* lights);
  void UpdateLights(const frame::DirtyLights* lights);
  void RemoveLights(const frame::RemovedLights* lights);

  void AddShadowForLight(const LightProxy& light);
  void UpdateShadowForLight(const LightProxy& light);
  void RemoveShadowForLight(light::LightHandle light_handle);

  void RebuildRenderJobs(const frame::FramePacket* packet);
  void UploadGpuLights(FrameInFlightIndex frame_index);
  void UploadGpuShadowData(FrameInFlightIndex frame_index);

  GpuLight GenerateGpuLight(const LightProxy& light) const;

  void InitializeShadowArrayResources();
  void DestroyShadowArrayResources();

  s32 AllocateShadowLayers(u32 layer_count);
  void FreeShadowLayers(s32 first_layer, u32 layer_count);

  void InitializeShadowResource(light::LightHandle light_handle,
                                const LightProxy& light,
                                ShadowResource& resource);
  void DestroyShadowResource(ShadowResource& resource);
  void RecreateShadowResourceIfNeeded(ShadowResource& resource,
                                      const LightProxy& light);

  ShadowResource* TryGetShadowResource(light::LightHandle light_handle) noexcept;
  const ShadowResource* TryGetShadowResource(
      light::LightHandle light_handle) const noexcept;

  bool IsLightSlotAlive(usize index) const noexcept;
  bool IsShadowSlotAlive(usize index) const noexcept;

  void PopulateCascadeSplits(const camera::CameraViewData* camera_data,
                             f32 max_distance, u32 cascade_count, f32 lambda,
                             f32* out_splits) const;

  math::Mat4 ComputeDirectionalCascadeViewProj(
      const math::Vec3& light_dir, const StaticArray<math::Vec3, 8>& corners,
      f32 cascade_near, f32 cascade_far) const;

  math::Mat4 ComputeSpotLightViewProj(const light::LightProperties& props,
                                      f32 max_distance) const;

  void EnsureStorageBufferCapacity(GlNativeStorageHandle& handle,
                                   GLsizeiptr& capacity,
                                   GLsizeiptr required_size);

  const TextureHandler* GetTextureHandler() const;

  memory::PlatformAllocator platform_allocator_{
      memory::kEngineMemoryTagRender};
  memory::FiberFreeListAllocator allocator_{sizeof(u32), 1024 * 64,
                                            memory::kEngineMemoryTagRender};

  Array<LightProxy> proxies_{};
  Array<ShadowResource> shadow_resources_{};

  Array<GlNativeStorageHandle> ssbo_lights_{};
  Array<GlNativeStorageHandle> ssbo_shadow_data_{};

  Array<GLsizeiptr> ssbo_lights_size_{};
  Array<GLsizeiptr> ssbo_shadow_data_size_{};

  TextureMap shadow_array_texture_map_{};

  Array<bool> shadow_layer_usage_{};

  const light::ShadowSettings* shadow_settings_{nullptr};
  frame::FrameArray<ShadowRenderJob>* render_jobs_{nullptr};

  TextureHandler* texture_handler_{nullptr};
  SamplerHandler* sampler_handler_{nullptr};
};
}  // namespace gl
}  // namespace render
}  // namespace comet

#endif  // COMET_RENDER_DRIVER_OPENGL_HANDLER_OPENGL_LIGHTING_HANDLER_H_