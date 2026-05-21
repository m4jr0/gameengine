// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_MEMORY_ALLOCATOR_SCRATCH_ALLOCATOR_H_
#define COMET_CORE_MEMORY_ALLOCATOR_SCRATCH_ALLOCATOR_H_

#include "comet/core/essentials.h"

namespace comet {
namespace memory {
class Allocator;

// The attached allocator is borrowed by the current thread. Scratch storage
// must not outlive its operation or be used across an arena reset.
void AttachScratchAllocator(Allocator* allocator);
void DetachScratchAllocator();
Allocator& GetScratchAllocator();
}  // namespace memory
}  // namespace comet

#endif  // COMET_CORE_MEMORY_ALLOCATOR_SCRATCH_ALLOCATOR_H_
