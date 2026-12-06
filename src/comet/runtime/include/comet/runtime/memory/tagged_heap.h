// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_MEMORY_TAGGED_HEAP_H_
#define COMET_RUNTIME_MEMORY_TAGGED_HEAP_H_

#include "comet/core/fiber/fiber_primitive.h"
#include "comet/runtime/conf/conf_manager.h"
#include "comet/runtime/conf/config_defaults.h"
#include "comet/runtime/conf/config_keys.h"
#include "comet/runtime/conf/config_value.h"
#include "comet/core/essentials.h"
#include "comet/runtime/memory/allocator/platform_allocator.h"
#include "comet/core/memory/memory.h"
#include "comet/runtime/memory/tagged_memory.h"
#include "comet/runtime/memory/memory_tag.h"
#include "comet/core/container/bitset.h"

namespace comet {
namespace memory {
struct TaggedHeapArena {
  TaggedHeapArena* next{nullptr};
  u8* head{nullptr};
  u8* end{nullptr};
  u8 data{0};
};

struct TaggedHeapStats {
  usize total_block_count{0};
  usize used_block_count{0};
  usize free_block_count{0};
  usize largest_free_range{0};
  usize free_range_count{0};
};

class TaggedHeap {
 public:
  TaggedHeap() = default;
  TaggedHeap(const TaggedHeap&) = delete;
  TaggedHeap(TaggedHeap&&) = delete;
  TaggedHeap& operator=(const TaggedHeap&) = delete;
  TaggedHeap& operator=(TaggedHeap&&) = delete;
  ~TaggedHeap();

  static TaggedHeap& Get();
  void Initialize();
  void Destroy();

  [[nodiscard]] void* Allocate(usize size, MemoryTag tag,
                               usize* out_size = nullptr);
  [[nodiscard]] void* AllocateAligned(usize size, Alignment align,
                                      MemoryTag tag, usize* out_size = nullptr);
  [[nodiscard]] void* AllocateBlock(MemoryTag tag, usize* out_size = nullptr);
  [[nodiscard]] void* AllocateBlockAligned(Alignment align, MemoryTag tag,
                                           usize* out_size = nullptr);
  [[nodiscard]] void* AllocateBlocks(usize count, MemoryTag tag,
                                     usize* out_size = nullptr);
  [[nodiscard]] void* AllocateBlocksAligned(usize count, Alignment align,
                                            MemoryTag tag,
                                            usize* out_size = nullptr);
  void DeallocateAll(MemoryTag tag);

  TaggedHeapStats GetStats() const;
  bool IsFragmentedFor(usize block_count) const;

  bool IsInitialized() const noexcept;
  usize GetBlockSize() const noexcept;

 private:
  static inline constexpr usize kBucketCount_{100};
  static inline constexpr usize kTagsPerBucketCount_{10};
  static inline constexpr usize kMaxTagCount_{kBucketCount_ *
                                              kTagsPerBucketCount_};

  struct TagBlockMap {
    MemoryTag tag{memory::kEngineMemoryTagUntagged};
    Bitset block_map{};
  };

  void* AllocateInternal(usize size, MemoryTag tag, usize& block_count);
  usize ResolveFreeBlocks(usize block_count) const;
  TagBlockMap* FindOrAddTag(MemoryTag tag);
  TaggedHeapStats GetStatsNoLock() const;

  bool is_initialized_{false};
  usize total_block_count_{0};
  usize block_size_{0};
  usize capacity_{COMET_CONF_U64(conf::kCoreTaggedHeapCapacity)};
  MemoryDescr memory_descr_{GetMemoryDescr()};
  Bitset global_block_map_{};
  TagBlockMap tag_block_maps_[kBucketCount_][kTagsPerBucketCount_]{};
  PlatformStackAllocator bitset_allocator_{};
  mutable fiber::FiberMutex mutex_{};
  void* memory_{nullptr};
};
}  // namespace memory
}  // namespace comet

#endif  // COMET_RUNTIME_MEMORY_TAGGED_HEAP_H_
