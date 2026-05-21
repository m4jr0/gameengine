// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_engine_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/engine/threading/engine_scheduler.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/fiber/fiber.h"
#include "comet/core/job/job.h"
#include "comet/core/job/scheduler.h"
#include "comet/core/job/scheduler_config.h"
#include "comet/core/memory/allocator/scratch_allocator.h"
#include "comet/core/memory/memory_utils.h"
#include "comet/core/string/tstring.h"
#include "comet/engine/threading/main_thread_worker_policy.h"
#include "comet/runtime/conf/conf_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/memory/allocator/stack_allocator.h"

namespace comet {
namespace engine {
void EngineScheduler::Initialize() {
  const auto large_fiber_count{
      static_cast<usize>(COMET_CONF_U16(conf::kCoreLargeFiberCount))};
  const auto gigantic_fiber_count{
      static_cast<usize>(COMET_CONF_U16(conf::kCoreGiganticFiberCount))};
  const auto job_queue_capacity{
      static_cast<usize>(COMET_CONF_U16(conf::kCoreJobQueueCount))};
  const auto counter_count{
      static_cast<usize>(COMET_CONF_U16(conf::kCoreJobCounterCount))};

  usize total_fiber_count{large_fiber_count + gigantic_fiber_count};
  usize total_fiber_stack_size{
      large_fiber_count *
          fiber::Fiber::GetAllocatedStackSize(fiber::kLargeStackSize) +
      gigantic_fiber_count *
          fiber::Fiber::GetAllocatedStackSize(fiber::kGiganticStackSize)};

#ifdef COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT
  const auto external_library_fiber_count{
      static_cast<usize>(COMET_CONF_U16(conf::kCoreExternalLibraryFiberCount))};

  total_fiber_count += external_library_fiber_count;
  total_fiber_stack_size += external_library_fiber_count *
                            fiber::Fiber::GetAllocatedStackSize(
                                fiber::kNormalExternalLibraryStackSize);
#endif  // COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT

  scheduler_fiber_object_allocator_ = memory::TaggedStackAllocator{
      total_fiber_count * sizeof(fiber::Fiber) + alignof(fiber::Fiber),
      memory::kEngineMemoryTagFiber};
  scheduler_fiber_object_allocator_.Initialize();

  // Every stack allocation may need padding to meet the stack alignment.
  const auto stack_alignment_padding{total_fiber_count *
                                     (memory::kStackAlignment - 1)};
  scheduler_fiber_stack_allocator_ = memory::TaggedStackAllocator{
      total_fiber_stack_size + stack_alignment_padding,
      memory::kEngineMemoryTagFiber};
  scheduler_fiber_stack_allocator_.Initialize();

  scheduler_counter_allocator_ = memory::TaggedStackAllocator{
      counter_count * sizeof(job::Counter) + alignof(job::Counter),
      memory::kEngineMemoryTagFiber};
  scheduler_counter_allocator_.Initialize();

  is_main_thread_worker_disabled_ = engine::IsMainThreadWorkerDisabled();

  const job::SchedulerConfig scheduler_config{
      .worker_lifecycle = {
          .attach =
              [] {
                auto* frame_allocator{
                    frame::FrameManager::Get().GetFrameAllocator()};
                frame::AttachFrameAllocator(frame_allocator);
                memory::AttachScratchAllocator(frame_allocator);
                frame::AttachDoubleFrameAllocator(
                    frame::FrameManager::Get().GetDoubleFrameAllocator());
              },
          .detach =
              [] {
                memory::DetachScratchAllocator();
                frame::DetachFrameAllocator();
                frame::DetachDoubleFrameAllocator();
              },
          .io_attach =
              [] {
                AttachTStringAllocator(
                    frame::FrameManager::Get().GetFrameAllocator());
              },
          .io_detach = [] { DetachTStringAllocator(); },
      },
      .allocators =
          {
              .job_queue_allocator = &scheduler_job_queue_allocator_,
              .worker_allocator = &scheduler_worker_allocator_,
              .fiber_queue_allocator = &scheduler_fiber_queue_allocator_,
              .fiber_object_allocator = &scheduler_fiber_object_allocator_,
              .fiber_stack_allocator = &scheduler_fiber_stack_allocator_,
              .fiber_life_cycle_allocator =
                  &scheduler_fiber_life_cycle_allocator_,
              .counter_queue_allocator = &scheduler_counter_queue_allocator_,
              .counter_allocator = &scheduler_counter_allocator_,
              .main_thread_queue_allocator =
                  &scheduler_main_thread_queue_allocator_,
          },
      .job_queue_capacity = job_queue_capacity,
      .counter_count = counter_count,
      .large_fiber_count = large_fiber_count,
      .gigantic_fiber_count = gigantic_fiber_count,

#ifdef COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT
      .external_library_fiber_count = external_library_fiber_count,
#endif  // COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT

      .forced_fiber_worker_count =
          COMET_CONF_U8(conf::kCoreForcedFiberWorkerCount),
      .forced_io_worker_count = COMET_CONF_U8(conf::kCoreForcedIOWorkerCount),
      .default_io_worker_count = 2,
      .promotion_interval = 1000,
      .is_main_thread_worker_disabled = is_main_thread_worker_disabled_,
  };

  auto& scheduler{job::Scheduler::Get()};
  scheduler.Configure(scheduler_config);
  scheduler.Initialize();
}

void EngineScheduler::Shutdown() {
  auto& scheduler{job::Scheduler::Get()};
  scheduler.Shutdown();

  scheduler_counter_allocator_.Destroy();
  scheduler_fiber_stack_allocator_.Destroy();
  scheduler_fiber_object_allocator_.Destroy();
}

bool EngineScheduler::IsMainThreadWorkerDisabled() const noexcept {
  return is_main_thread_worker_disabled_;
}
}  // namespace engine
}  // namespace comet
