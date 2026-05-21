// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_core_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/core/memory/allocator/default_allocator.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/scratch_allocator.h"
#include "comet/core/memory/allocator/system_allocator.h"

namespace comet {
namespace memory {
namespace {
// Provide a fallback until a default allocator is attached.
SystemAllocator fallback_allocator{};
Allocator* default_allocator{&fallback_allocator};
bool is_custom_allocator_attached{false};
thread_local Allocator* scratch_allocator{nullptr};
}  // namespace

void AttachDefaultAllocator(Allocator* allocator) {
  COMET_ASSERT(allocator != nullptr, "memory::AttachDefaultAllocator",
               "allocator is null");
  COMET_ASSERT(!is_custom_allocator_attached, "memory::AttachDefaultAllocator",
               "default allocator is already attached");

  default_allocator = allocator;
  is_custom_allocator_attached = true;
}

void DetachDefaultAllocator() {
  COMET_ASSERT(is_custom_allocator_attached, "memory::DetachDefaultAllocator",
               "no custom allocator is attached");

  default_allocator = &fallback_allocator;
  is_custom_allocator_attached = false;
}

Allocator& GetDefaultAllocator() { return *default_allocator; }

bool IsDefaultAllocatorAttached() { return is_custom_allocator_attached; }

void AttachScratchAllocator(Allocator* allocator) {
  COMET_ASSERT(allocator != nullptr, "memory::AttachScratchAllocator",
               "allocator is null");
  COMET_ASSERT(scratch_allocator == nullptr, "memory::AttachScratchAllocator",
               "scratch allocator is already attached");
  scratch_allocator = allocator;
}

void DetachScratchAllocator() {
  COMET_ASSERT(scratch_allocator != nullptr, "memory::DetachScratchAllocator",
               "no scratch allocator is attached");
  scratch_allocator = nullptr;
}

Allocator& GetScratchAllocator() {
  return scratch_allocator != nullptr ? *scratch_allocator
                                      : GetDefaultAllocator();
}
}  // namespace memory
}  // namespace comet
