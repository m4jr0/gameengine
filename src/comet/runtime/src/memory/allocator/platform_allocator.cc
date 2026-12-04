// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/memory/memory_tag.h"
#include "comet/runtime/memory/allocator/platform_allocator.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/memory_utils.h"
#include "comet/runtime/memory/tagged_memory.h"

namespace comet {
namespace memory {
PlatformAllocator::PlatformAllocator(MemoryTag memory_tag) // >:3 Rename to something else... (same with stack)
    : memory_tag_{memory_tag} {}

void* PlatformAllocator::AllocateAligned(usize size, Alignment align) {
  return memory::AllocateAligned(size, align, memory_tag_);
}

void PlatformAllocator::Deallocate(void* ptr) { memory::Deallocate(ptr); }

PlatformStackAllocator::PlatformStackAllocator(usize capacity,
                                               MemoryTag memory_tag)
    : memory_tag_{memory_tag},
      capacity_{capacity},
      root_{nullptr},
      marker_{root_} {}

PlatformStackAllocator::PlatformStackAllocator(
    PlatformStackAllocator&& other) noexcept
    : StatefulAllocator{std::move(other)},
      memory_tag_{other.memory_tag_},
      capacity_{other.capacity_},
      root_{other.root_},
      marker_{other.marker_} {
  other.memory_tag_ = memory::kEngineMemoryTagUntagged;
  other.capacity_ = 0;
  other.root_ = nullptr;
  other.marker_ = nullptr;
}

PlatformStackAllocator& PlatformStackAllocator::operator=(
    PlatformStackAllocator&& other) noexcept {
  if (this == &other) {
    return *this;
  }

  if (root_ != nullptr) {
    memory::Deallocate(root_);
  }

  StatefulAllocator::operator=(other);
  memory_tag_ = other.memory_tag_;
  capacity_ = other.capacity_;
  root_ = other.root_;
  marker_ = other.marker_;

  other.memory_tag_ = memory::kEngineMemoryTagUntagged;
  other.capacity_ = 0;
  other.root_ = nullptr;
  other.marker_ = nullptr;

  return *this;
}

void* PlatformStackAllocator::AllocateAligned(usize size, Alignment align) {
  COMET_ASSERT(size > 0, "PlatformStackAllocator::AllocateAligned",
               "allocation size is zero");

  auto* p{AlignPointer(marker_, align)};

  COMET_ASSERT(
      p + size <= root_ + capacity_, "PlatformStackAllocator::AllocateAligned",
      "allocation exceeds capacity", "size", size, "capacity", capacity_);

  marker_ = p + size;
  return p;
}

void PlatformStackAllocator::Deallocate(void*) {
  // A stack allocator does not support individual deallocations, as it is
  // intended for temporary data only. Memory is only released when Clear() is
  // called, which resets the entire stack.
}

void PlatformStackAllocator::Clear() { marker_ = root_; }

void PlatformStackAllocator::OnInitialize() {
  COMET_ASSERT(capacity_ > 0, "PlatformStackAllocator::OnInitialize",
               "capacity is invalid", "capacity", capacity_);

  root_ = memory::AllocateMany<u8>(capacity_, memory_tag_);
  marker_ = root_;
}

void PlatformStackAllocator::OnDestroy() {
  memory::Deallocate(root_);
  root_ = nullptr;
  capacity_ = 0;
  marker_ = nullptr;
}
}  // namespace memory
}  // namespace comet
