// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TESTS_ENGINE_TEST_ALLOCATOR_H_
#define COMET_TESTS_ENGINE_TEST_ALLOCATOR_H_

// External. ///////////////////////////////////////////////////////////////////
#include <atomic>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/system_allocator.h"

namespace comet {
namespace comettests {
// Count requests reaching the test system allocator, including workers.
// Frame arenas, tagged pools and external library allocations are separate.
class TestAllocator final : public memory::Allocator {
 public:
  void* AllocateAligned(usize size, memory::Alignment alignment) override {
    auto* ptr{system_.AllocateAligned(size, alignment)};
    if (ptr) {
      calls.fetch_add(1, std::memory_order_relaxed);
      bytes.fetch_add(size, std::memory_order_relaxed);
      live.fetch_add(1, std::memory_order_relaxed);
    }
    return ptr;
  }

  void Deallocate(void* ptr) override {
    if (ptr) live.fetch_sub(1, std::memory_order_relaxed);
    system_.Deallocate(ptr);
  }

  std::atomic<usize> calls{0};
  std::atomic<usize> bytes{0};
  std::atomic<usize> live{0};

 private:
  memory::SystemAllocator system_{};
};
}  // namespace comettests
}  // namespace comet

#endif  // COMET_TESTS_ENGINE_TEST_ALLOCATOR_H_
