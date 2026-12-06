// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_DRIVER_VULKAN_HANDER_VULKAN_PIPELINE_HANDLER_H_
#define COMET_RENDER_DRIVER_VULKAN_HANDER_VULKAN_PIPELINE_HANDLER_H_

// External. ///////////////////////////////////////////////////////////////////
#include "vulkan/vulkan.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/handle/handle_pool.h"
#include "comet/runtime/memory/memory_tag.h"
#include "comet/core/essentials.h"
#include "comet/runtime/memory/allocator/free_list_allocator.h"
#include "comet/core/container/array.h"
#include "comet/core/handle/handle.h"
#include "comet/render/driver/vulkan/handler/vulkan_handler.h"
#include "comet/render/driver/vulkan/handler/vulkan_render_pass_handler.h"
#include "comet/render/driver/vulkan/type/vulkan_pipeline.h"

namespace comet {
namespace render {
namespace vk {

struct PipelineHandlerDescr : HandlerDescr {
  const RenderPassHandler* render_pass_handler{nullptr};
};

class PipelineHandler : public Handler {
 public:
  PipelineHandler() = delete;
  explicit PipelineHandler(const PipelineHandlerDescr& descr);
  PipelineHandler(const PipelineHandler&) = delete;
  PipelineHandler(PipelineHandler&&) = delete;
  PipelineHandler& operator=(const PipelineHandler&) = delete;
  PipelineHandler& operator=(PipelineHandler&&) = delete;
  ~PipelineHandler() override = default;

  [[nodiscard]] PipelineLayoutHandle GenerateLayout(
      const PipelineLayoutDescr& descr);
  [[nodiscard]] PipelineHandle Generate(const GraphicsPipelineDescr& descr);
  [[nodiscard]] PipelineHandle Generate(const ComputePipelineDescr& descr);

  void DestroyLayout(PipelineLayoutHandle handle);
  void Destroy(PipelineHandle handle);

  void Bind(PipelineHandle handle);

  void Reset();

  VkPipelineLayout GetNativeLayoutHandle(PipelineHandle handle) const;
  VkPipelineLayout GetNativeLayoutHandle(PipelineLayoutHandle handle) const;
  VkPipeline GetNativeHandle(PipelineHandle handle) const;
  PipelineBindType GetBindType(PipelineHandle handle) const;

 protected:
  void OnInitialize() override;
  void OnShutdown() override;

 private:
  Pipeline* Get(PipelineHandle handle);
  const Pipeline* Get(PipelineHandle handle) const;
  Pipeline* TryGet(PipelineHandle handle);
  const Pipeline* TryGet(PipelineHandle handle) const;

  PipelineLayout* GetLayout(PipelineLayoutHandle handle);
  const PipelineLayout* GetLayout(PipelineLayoutHandle handle) const;
  PipelineLayout* TryGetLayout(PipelineLayoutHandle handle);
  const PipelineLayout* TryGetLayout(PipelineLayoutHandle handle) const;

  void DestroyPipelineObject(Pipeline* pipeline);
  void DestroyPipelineLayoutObject(PipelineLayout* layout);

  memory::FiberFreeListAllocator allocator_{
      math::Max(sizeof(Pipeline), sizeof(PipelineLayout)), 256,
      memory::kEngineMemoryTagRender};

  HandlePool<PipelineHandleTag> pipeline_pool_{};
  HandlePool<PipelineLayoutHandleTag> layout_pool_{};

  Array<Pipeline*> pipelines_{};
  Array<PipelineLayout*> layouts_{};

  PipelineHandle bound_pipeline_{};

  const RenderPassHandler* render_pass_handler_{nullptr};
};

}  // namespace vk
}  // namespace render
}  // namespace comet

#endif  // COMET_RENDER_DRIVER_VULKAN_HANDER_VULKAN_PIPELINE_HANDLER_H_