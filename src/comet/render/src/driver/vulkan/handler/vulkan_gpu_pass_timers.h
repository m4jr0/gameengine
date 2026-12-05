// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_DRIVER_VULKAN_HANDLER_VULKAN_GPU_PASS_TIMERS_H_
#define COMET_RENDER_DRIVER_VULKAN_HANDLER_VULKAN_GPU_PASS_TIMERS_H_

#include <vector>

#include "comet/render/driver/vulkan/vulkan_context.h"

#include "../../../perf_gpu_timers.h"

namespace comet::render::vk {
class GpuPassTimers {
 public:
  explicit GpuPassTimers(const Context& context)
      : device_{context.GetDevice().GetHandle()},
        period_{context.GetDevice().GetProperties().limits.timestampPeriod},
        used_(context.GetMaxFramesInFlight(), 0) {
    u32 count{0};
    const auto physical{context.GetPhysicalDeviceHandle()};
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families.data());
    const auto graphics{context.GetDevice().GetGraphicsQueueContext().family_index};
    if (graphics >= count || families[graphics].timestampValidBits == 0) {
      return;
    }
    bits_ = families[graphics].timestampValidBits;

    VkQueryPoolCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    create_info.queryType = VK_QUERY_TYPE_TIMESTAMP;
    create_info.queryCount = static_cast<u32>(used_.size()) * perf::kGpuQueryCount;
    if (vkCreateQueryPool(device_, &create_info, nullptr, &pool_) != VK_SUCCESS) {
      pool_ = VK_NULL_HANDLE;
    }
  }

  ~GpuPassTimers() {
    if (!IsSupported()) {
      return;
    }

    // ViewHandler shutdown already follows the driver's device-idle wait.
    for (u32 slot{0}; slot < used_.size(); ++slot) {
      ReadSlot(slot);
    }
    summary_.Print();
    vkDestroyQueryPool(device_, pool_, nullptr);
  }

  bool IsSupported() const { return pool_ != VK_NULL_HANDLE; }

  void BeginFrame(const Context& context) {
    // The driver has already waited for this frame slot's normal render fence.
    frame_slot_ = static_cast<u32>(context.GetFrameInFlightIndex());
    command_ = context.GetFrameData().command_buffer_handle;
    ReadSlot(frame_slot_);
    summary_.NextFrame();

    used_[frame_slot_] = 0;
    vkCmdResetQueryPool(command_, pool_, FirstQuery(frame_slot_),
                        perf::kGpuQueryCount);
  }

  void Stamp(perf::GpuPass pass, bool end) {
    const auto index{2 * static_cast<unsigned>(pass) + (end ? 1u : 0u)};
    // Completion markers on both boundaries avoid measuring prior passes'
    // outstanding work as part of this span, without adding GPU barriers.
    vkCmdWriteTimestamp(command_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pool_,
                        FirstQuery(frame_slot_) + index);
    used_[frame_slot_] |= 1u << index;
  }

 private:
  static constexpr u32 FirstQuery(u32 slot) {
    return slot * perf::kGpuQueryCount;
  }

  void ReadSlot(u32 slot) {
    for (unsigned i{0}; i < perf::kGpuPassCount; ++i) {
      const auto index{2 * i};
      if ((used_[slot] & (3u << index)) != (3u << index)) {
        continue;
      }

      std::uint64_t stamps[2]{};
      if (vkGetQueryPoolResults(device_, pool_, FirstQuery(slot) + index, 2,
                                sizeof(stamps), stamps, sizeof(stamps[0]),
                                VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
        const auto delta{perf::TimestampDelta(stamps[0], stamps[1], bits_)};
        summary_.Add(i, static_cast<double>(delta) * period_);
      }
    }
  }

  VkDevice device_;
  double period_;
  std::vector<unsigned> used_;
  unsigned bits_{0};
  VkQueryPool pool_{VK_NULL_HANDLE};
  u32 frame_slot_{0};
  VkCommandBuffer command_{VK_NULL_HANDLE};
  perf::GpuPassSummary summary_{"Vulkan"};
};
}  // namespace comet::render::vk

#endif  // COMET_RENDER_DRIVER_VULKAN_HANDLER_VULKAN_GPU_PASS_TIMERS_H_
