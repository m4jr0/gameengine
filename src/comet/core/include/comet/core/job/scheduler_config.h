// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_JOB_SCHEDULER_CONFIG_H_
#define COMET_CORE_JOB_SCHEDULER_CONFIG_H_

#include "comet/core/essentials.h"
#include "comet/core/job/worker_hooks.h"
#include "comet/core/memory/allocator/allocator.h"

namespace comet {
namespace job {
struct SchedulerAllocators {
  memory::Allocator* job_queue_allocator{nullptr};
  memory::Allocator* worker_allocator{nullptr};

  memory::Allocator* fiber_queue_allocator{nullptr};
  memory::Allocator* fiber_object_allocator{nullptr};
  memory::Allocator* fiber_stack_allocator{nullptr};
  memory::Allocator* fiber_life_cycle_allocator{nullptr};

  memory::Allocator* counter_queue_allocator{nullptr};
  memory::Allocator* counter_allocator{nullptr};

  memory::Allocator* main_thread_queue_allocator{nullptr};
};

struct SchedulerConfig {
  WorkerLifecycleCallbacks worker_lifecycle{};

  SchedulerAllocators allocators{};

  usize job_queue_capacity{0};
  usize counter_count{0};

  usize large_fiber_count{0};
  usize gigantic_fiber_count{0};

// Optional pool for jobs that need larger stacks when calling external libraries.
#ifdef COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT
  usize external_library_fiber_count{0};
#endif  // COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT

  // Internal queue defaults; callers can override these when needed.
  usize fiber_life_cycle_queue_capacity{128};
  usize main_thread_queue_capacity{16};

  u8 forced_fiber_worker_count{0};
  u8 forced_io_worker_count{0};
  u8 default_io_worker_count{2};

  u32 promotion_interval{1000};

  bool is_main_thread_worker_disabled{false};
};
namespace internal {
constexpr usize ResolveFiberWorkerCount(usize thread_budget, usize io_workers,
                                        usize requested, bool main_disabled) {
  // Worker zero is reserved for the main thread; when it only pumps the
  // main-thread queue, at least one other worker must run fiber jobs.
  const usize minimum{main_disabled ? 2u : 1u};
  if (requested == 0) {
    requested = thread_budget > io_workers ? thread_budget - io_workers : 0;
  }
  return requested < minimum ? minimum : requested;
}
}  // namespace internal
}  // namespace job
}  // namespace comet

#endif  // COMET_CORE_JOB_SCHEDULER_CONFIG_H_