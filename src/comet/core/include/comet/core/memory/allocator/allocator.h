// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_MEMORY_ALLOCATOR_ALLOCATOR_H_
#define COMET_CORE_MEMORY_ALLOCATOR_ALLOCATOR_H_

// External. ///////////////////////////////////////////////////////////////////
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/memory/memory.h"
#include "comet/core/memory/memory_utils.h"

namespace comet {
namespace memory {
class Allocator {
 public:
  virtual ~Allocator() = default;

  [[nodiscard]] void* Allocate(usize size);

  template <typename T>
  [[nodiscard]] T* AllocateMany(usize count) {
    return static_cast<T*>(AllocateAligned(sizeof(T) * count, alignof(T)));
  }

  template <typename T>
  [[nodiscard]] T* AllocateOne() {
    return AllocateMany<T>(1);
  }

  template <typename T, typename... Targs>
  [[nodiscard]] T* AllocateOneAndPopulate(Targs... args) {
    auto* ptr{AllocateOne<T>()};
    return Populate<T>(ptr, std::forward<Targs>(args)...);
  }

  [[nodiscard]] virtual void* AllocateAligned(usize size, Alignment align) = 0;
  virtual void Deallocate(void* ptr) = 0;
};
}  // namespace memory
}  // namespace comet

#endif  // COMET_CORE_MEMORY_ALLOCATOR_ALLOCATOR_H_
