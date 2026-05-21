// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_DRIVER_VULKAN_HANDLER_VULKAN_SAMPLER_HANDLER_H_
#define COMET_RENDER_DRIVER_VULKAN_HANDLER_VULKAN_SAMPLER_HANDLER_H_

#include "comet/core/essentials.h"
#include "comet/render/driver/vulkan/handler/vulkan_handler.h"
#include "comet/render/driver/vulkan/type/vulkan_sampler.h"
#include "comet/render/render_handle.h"
#include "comet/runtime/memory/allocator/free_list_allocator.h"
#include "comet/runtime/memory/allocator/tagged_allocator.h"
#include "comet/runtime/memory/memory_tag.h"
#include "comet/runtime/shared_instance_registry.h"

namespace comet {
namespace render {
namespace vk {
using SamplerHandlerDescr = HandlerDescr;

class SamplerHandler : public Handler {
 public:
  SamplerHandler() = delete;
  explicit SamplerHandler(const SamplerHandlerDescr& descr);
  SamplerHandler(const SamplerHandler&) = delete;
  SamplerHandler(SamplerHandler&&) = delete;
  SamplerHandler& operator=(const SamplerHandler&) = delete;
  SamplerHandler& operator=(SamplerHandler&&) = delete;
  ~SamplerHandler() override = default;

  SamplerHandle GetOrGenerate(const SamplerDescr& descr);
  void Destroy(SamplerHandle handle);

  const Sampler* Get(SamplerHandle handle) const;

 protected:
  void OnInitialize() override;
  void OnShutdown() override;

 private:
  Sampler* Get(SamplerHandle handle);

  Sampler* GenerateSampler(SamplerKey key, const SamplerDescr& descr);
  void DestroySampler(Sampler* sampler);

  memory::TaggedSystemAllocator cache_allocator_{
      memory::kEngineMemoryTagRender};

  memory::FiberFreeListAllocator allocator_{sizeof(Sampler), 256,
                                            memory::kEngineMemoryTagRender};

  SharedInstanceRegistry<SamplerKey, SamplerTag, Sampler> samplers_{};
};
}  // namespace vk
}  // namespace render
}  // namespace comet

#endif  // COMET_RENDER_DRIVER_VULKAN_HANDLER_VULKAN_SAMPLER_HANDLER_H_
