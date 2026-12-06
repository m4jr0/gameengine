// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_DRIVER_VULKAN_VULKAN_ALLOC_H_
#define COMET_RENDER_DRIVER_VULKAN_VULKAN_ALLOC_H_

// External. ///////////////////////////////////////////////////////////////////
#include "vma/vk_mem_alloc.h"
#include "vulkan/vulkan.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"

namespace comet {
namespace render {
namespace vk {
struct MemoryCallbacks {
  static MemoryCallbacks Get();

  const VkAllocationCallbacks* GetAllocCallbacksHandle() const noexcept;
  const VmaDeviceMemoryCallbacks* GetDeviceCallbacksHandle() const noexcept;

 private:
  MemoryCallbacks();

  VkAllocationCallbacks allocationCallbacks{};
  VmaDeviceMemoryCallbacks memory_callbacks{};
};
}  // namespace vk
}  // namespace render
}  // namespace comet

#endif  // COMET_RENDER_DRIVER_VULKAN_VULKAN_ALLOC_H_
