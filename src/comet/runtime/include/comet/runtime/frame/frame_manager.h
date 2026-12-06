// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_COMET_RUNTIME_FRAME_FRAME_MANAGER_H_
#define COMET_COMET_RUNTIME_FRAME_FRAME_MANAGER_H_

#include "comet/core/fiber/fiber_primitive.h"
#include "comet/core/essentials.h"
#include "comet/runtime/frame/frame_allocator.h"
#include "comet/runtime/frame/frame_packet.h"
#include "comet/runtime/manager.h"

namespace comet {
namespace frame {
struct InFlightFramePackets {
  FramePacket* logic_frame_packet{nullptr};
  FramePacket* rendering_frame_packet{nullptr};
};

class FrameManager : public Manager {
 public:
  static FrameManager& Get();

  FrameManager();
  FrameManager(const FrameManager&) = delete;
  FrameManager(FrameManager&&) = delete;
  FrameManager& operator=(const FrameManager&) = delete;
  FrameManager& operator=(FrameManager&&) = delete;
  ~FrameManager() override = default;

  void Update();

  void WaitForNextFrame();

  FramePacket* GetLogicFramePacket();
  const FramePacket* GetLogicFramePacket() const;
  FramePacket* GetRenderingFramePacket();
  const FramePacket* GetRenderingFramePacket() const;
  InFlightFramePackets& GetInFlightFramePackets();

  memory::Allocator* GetFrameAllocator();
  memory::Allocator* GetDoubleFrameAllocator();

 protected:
  void OnInitialize() override;
  void OnShutdown() override;

 private:
  void ClearAndSwapAllocators();
  void ClearAndSwapAllocator(FiberFrameAllocator& frame_allocator,
                             FiberDoubleFrameAllocator& double_allocator);
  void ClearAndSwapAllocator(IOFrameAllocator& frame_allocator,
                             IODoubleFrameAllocator& double_allocator);

  void UpdateInFlightFrames();
  void StepFrame();

  static inline constexpr usize kInFlightFramePacketCount_{3};
  static inline constexpr usize kFramePacketCount_{16};
  static_assert(kFramePacketCount_ >= kInFlightFramePacketCount_,
                "kFramePacketCount_ must be >= kInFlightFramePacketCount_");

  FrameCount frame_count_{kInFlightFramePacketCount_ - 1};
  usize frame_allocator_cursor_{0};
  InFlightFramePackets in_flight_frames_{nullptr, nullptr};
  FramePacket* frame_packets_{nullptr};

  // Allocators.
  usize fiber_frame_allocator_capacity_{0};
  usize io_frame_allocator_capacity_{0};

  FiberFrameAllocator fiber_frame_allocator_;
  IOFrameAllocator io_frame_allocator_;
  FiberDoubleFrameAllocator fiber_double_frame_allocator_;
  IODoubleFrameAllocator io_double_frame_allocator_;

  fiber::FiberMutex frame_mutex_{};
  fiber::FiberCV frame_cv_{};
};
}  // namespace frame
}  // namespace comet

#endif  // COMET_COMET_RUNTIME_FRAME_FRAME_MANAGER_H_
