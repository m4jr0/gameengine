// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_MEMORY_ALLOCATOR_TAGGED_ALLOCATOR_H_
#define COMET_RUNTIME_MEMORY_ALLOCATOR_TAGGED_ALLOCATOR_H_

#include "comet/core/essentials.h"
#include "comet/core/memory/allocator/allocator.h"
#include "comet/core/memory/allocator/stateful_allocator.h"
#include "comet/core/memory/memory.h"
#include "comet/runtime/memory/memory_tag.h"
#include "comet/runtime/memory/tagged_memory.h"

namespace comet {
namespace memory {
class TaggedSystemAllocator : public Allocator {
 public:
  TaggedSystemAllocator(MemoryTag memory_tag);
  TaggedSystemAllocator(const TaggedSystemAllocator&) = default;
  TaggedSystemAllocator(TaggedSystemAllocator&&) = default;
  TaggedSystemAllocator& operator=(const TaggedSystemAllocator&) = default;
  TaggedSystemAllocator& operator=(TaggedSystemAllocator&&) = default;
  ~TaggedSystemAllocator() override = default;

  [[nodiscard]] virtual void* AllocateAligned(usize size,
                                              Alignment align) override;
  virtual void Deallocate(void* ptr) override;

 private:
  MemoryTag memory_tag_{memory::kEngineMemoryTagUntagged};
};

class TaggedStackAllocator : public StatefulAllocator {
 public:
  TaggedStackAllocator() = default;
  TaggedStackAllocator(usize capacity, MemoryTag memory_tag);
  TaggedStackAllocator(const TaggedStackAllocator&) = delete;
  TaggedStackAllocator(TaggedStackAllocator&& other) noexcept;
  TaggedStackAllocator& operator=(const TaggedStackAllocator&) = delete;
  TaggedStackAllocator& operator=(TaggedStackAllocator&& other) noexcept;

  [[nodiscard]] void* AllocateAligned(usize size, Alignment align) override;
  void Deallocate(void*) override;

  // These functions are not thread-safe and must only be called during specific
  // synchronization points.
  void Clear();

 protected:
  void OnInitialize() override;
  void OnDestroy() override;

 private:
  using TaggedStackAllocatorMarker = u8*;

  MemoryTag memory_tag_{memory::kEngineMemoryTagUntagged};
  usize capacity_{0};
  u8* root_{nullptr};
  TaggedStackAllocatorMarker marker_{nullptr};
};
}  // namespace memory
}  // namespace comet

#endif  // COMET_RUNTIME_MEMORY_ALLOCATOR_TAGGED_ALLOCATOR_H_
