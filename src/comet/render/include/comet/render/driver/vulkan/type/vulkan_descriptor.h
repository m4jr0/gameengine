// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_DRIVER_VULKAN_TYPE_VULKAN_DESCRIPTOR_H_
#define COMET_RENDER_DRIVER_VULKAN_TYPE_VULKAN_DESCRIPTOR_H_

#include "comet/core/essentials.h"

namespace comet {
namespace render {
namespace vk {
constexpr auto kDescriptorSetMaxLayoutCount{8};
constexpr auto kDescriptorBindingMaxCount{32};

enum class DescriptorType { Unknown = 0, Static, Dynamic };
}  // namespace vk
}  // namespace render
}  // namespace comet

#endif  // COMET_RENDER_DRIVER_VULKAN_TYPE_VULKAN_DESCRIPTOR_H_
