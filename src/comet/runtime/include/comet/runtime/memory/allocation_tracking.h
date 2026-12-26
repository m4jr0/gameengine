// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_MEMORY_ALLOCATION_TRACKING_H_
#define COMET_RUNTIME_MEMORY_ALLOCATION_TRACKING_H_

#include "comet/core/core_define.h"

// TODO(m4jr0): Improve allocation tracking for MSVC and other compilers.
// Currently, tracking is partially functional on MSVC and not working properly
// on GCC. Tag allocation, however, appears to be functioning correctly in both
// cases.

#ifdef COMET_DEBUG_TRACK_ALLOCATIONS
// External. ///////////////////////////////////////////////////////////////////
#include <atomic>
#include <mutex>
#include <shared_mutex>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/map.h"
#include "comet/core/essentials.h"
#include "comet/core/memory/allocator/allocator.h"
#include "comet/core/memory/memory.h"
#include "comet/runtime/memory/allocator/tagged_allocator.h"
#include "comet/runtime/memory/memory_tag.h"

#ifdef COMET_MSVC
#include "comet/core/windows.h"
#else
// External. ///////////////////////////////////////////////////////////////////
#include <dlfcn.h>
#include <sys/mman.h>
////////////////////////////////////////////////////////////////////////////////
#endif  // COMET_MSVC

namespace comet {
namespace memory {
struct MemoryTagUseSnapshot {
  memory::MemoryTag tag{memory::kEngineMemoryTagInvalid};
  usize size{0};
};

struct MemoryUseSnapshot {
  static constexpr usize kMaxTagCount{512};

  usize memory_use{0};
  usize tag_count{0};
  MemoryTagUseSnapshot tags[kMaxTagCount]{};
};

void InitializeAllocationTracking();
void DestroyAllocationTracking();
void RegisterPlatformAllocation(void* ptr, usize size, MemoryTag memory_tag);
void RegisterPlatformDeallocation(void* ptr);
void RegisterTagAllocation(usize size, MemoryTag memory_tag);
void RegisterTagDeallocation(usize size, MemoryTag memory_tag);
void RegisterTaggedHeapPoolAllocation(usize size);
void RegisterTaggedHeapPoolDeallocation(usize size);
void RegisterTaggedHeapAllocation(usize size, MemoryTag memory_tag);
void RegisterTaggedHeapDeallocation(MemoryTag memory_tag);

usize GetTotalAllocatedMemory();
usize GetTotalFreedMemory();
usize GetMemoryUse();
Map<MemoryTag, usize> GetTagUse();
void UpdateMemoryUseSnapshot();
MemoryUseSnapshot GetLatestMemoryUseSnapshot();
}  // namespace memory
}  // namespace comet

#define COMET_INITIALIZE_ALLOCATION_TRACKING() \
  comet::memory::InitializeAllocationTracking()
#define COMET_DESTROY_ALLOCATION_TRACKING() \
  comet::memory::DestroyAllocationTracking()
#define COMET_REGISTER_PLATFORM_ALLOCATION(ptr, size, memory_tag) \
  comet::memory::RegisterPlatformAllocation(ptr, size, memory_tag)
#define COMET_REGISTER_PLATFORM_DEALLOCATION(ptr) \
  comet::memory::RegisterPlatformDeallocation(ptr)
#define COMET_REGISTER_TAG_ALLOCATION(size, memory_tag) \
  comet::memory::RegisterTagAllocation(size, memory_tag)
#define COMET_REGISTER_TAG_DEALLOCATION(size, memory_tag) \
  comet::memory::RegisterTagDeallocation(size, memory_tag)
#define COMET_REGISTER_TAGGED_HEAP_POOL_ALLOCATION(size) \
  comet::memory::RegisterTaggedHeapPoolAllocation(size)
#define COMET_REGISTER_TAGGED_HEAP_POOL_DEALLOCATION(size) \
  comet::memory::RegisterTaggedHeapPoolDeallocation(size)
#define COMET_REGISTER_TAGGED_HEAP_ALLOCATION(size, memory_tag) \
  comet::memory::RegisterTaggedHeapAllocation(size, memory_tag)
#define COMET_REGISTER_TAGGED_HEAP_DEALLOCATION(memory_tag) \
  comet::memory::RegisterTaggedHeapDeallocation(memory_tag)
#define COMET_GET_MEMORY_USE(handle) handle = comet::memory::GetMemoryUse()
#define COMET_GET_TAG_USE(handle) handle = comet::memory::GetTagUse()
#define COMET_UPDATE_MEMORY_USE_SNAPSHOT() \
  comet::memory::UpdateMemoryUseSnapshot()
#define COMET_GET_LATEST_MEMORY_USE_SNAPSHOT(handle) \
  handle = comet::memory::GetLatestMemoryUseSnapshot()

#ifdef COMET_MSVC
#endif  // COMET_MSVC
#else
#define COMET_INITIALIZE_ALLOCATION_TRACKING()
#define COMET_DESTROY_ALLOCATION_TRACKING()
#define COMET_REGISTER_PLATFORM_ALLOCATION(ptr, size, memory_tag)
#define COMET_REGISTER_PLATFORM_DEALLOCATION(ptr)
#define COMET_REGISTER_TAG_ALLOCATION(size, memory_tag)
#define COMET_REGISTER_TAG_DEALLOCATION(size, memory_tag)
#define COMET_REGISTER_TAGGED_HEAP_POOL_ALLOCATION(size)
#define COMET_REGISTER_TAGGED_HEAP_POOL_DEALLOCATION(size)
#define COMET_REGISTER_TAGGED_HEAP_ALLOCATION(size, memory_tag)
#define COMET_REGISTER_TAGGED_HEAP_DEALLOCATION(memory_tag)
#define COMET_GET_MEMORY_USE(handle)
#define COMET_GET_TAG_USE(handle)
#define COMET_UPDATE_MEMORY_USE_SNAPSHOT()
#define COMET_GET_LATEST_MEMORY_USE_SNAPSHOT(handle)
#endif  // COMET_DEBUG_TRACK_ALLOCATIONS

#endif  // COMET_RUNTIME_MEMORY_ALLOCATION_TRACKING_H_
