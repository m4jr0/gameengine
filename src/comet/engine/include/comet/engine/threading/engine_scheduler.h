// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_ENGINE_THREADING_ENGINE_SCHEDULER_H_
#define COMET_ENGINE_THREADING_ENGINE_SCHEDULER_H_

#include "comet/core/essentials.h"
#include "comet/runtime/memory/allocator/tagged_allocator.h"
#include "comet/runtime/memory/memory_tag.h"

namespace comet {
namespace engine {
class EngineScheduler {
 public:
  void Initialize();
  void Shutdown();

  [[nodiscard]] bool IsMainThreadWorkerDisabled() const noexcept;

 private:
  bool is_main_thread_worker_disabled_{false};

  memory::TaggedSystemAllocator scheduler_job_queue_allocator_{
      memory::kEngineMemoryTagFiber};
  memory::TaggedSystemAllocator scheduler_worker_allocator_{
      memory::kEngineMemoryTagFiber};
  memory::TaggedSystemAllocator scheduler_fiber_queue_allocator_{
      memory::kEngineMemoryTagFiber};
  memory::TaggedSystemAllocator scheduler_counter_queue_allocator_{
      memory::kEngineMemoryTagFiber};
  memory::TaggedSystemAllocator scheduler_fiber_life_cycle_allocator_{
      memory::kEngineMemoryTagFiber};
  memory::TaggedSystemAllocator scheduler_main_thread_queue_allocator_{
      memory::kEngineMemoryTagMainThread};

  memory::TaggedStackAllocator scheduler_fiber_object_allocator_{};
  memory::TaggedStackAllocator scheduler_fiber_stack_allocator_{};
  memory::TaggedStackAllocator scheduler_counter_allocator_{};
};
}  // namespace engine
}  // namespace comet

#endif  // COMET_ENGINE_THREADING_ENGINE_SCHEDULER_H_
