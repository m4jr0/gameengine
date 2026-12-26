// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "tests_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/frame/frame_manager.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/job/worker_context.h"
#include "comet/runtime/conf/conf_manager.h"
#include "comet/runtime/conf/config_keys.h"
#include "comet/runtime/memory/tagged_heap.h"

TEST_CASE("Frame allocator capacities refresh on reinitialization",
          "[comet::frame]") {
  using namespace comet;

  constexpr usize kFirstFiberBlocks{2};
  constexpr usize kFirstIoBlocks{2};
  constexpr usize kSecondFiberBlocks{3};
  constexpr usize kSecondIoBlocks{4};

  // Count one single-frame stack and two double-frame stacks.
  constexpr usize kFrameStackCount{3};
  constexpr usize kExtraIoBlocks{kSecondIoBlocks - kFirstIoBlocks};

  auto& manager{frame::FrameManager::Get()};
  auto& heap{memory::TaggedHeap::Get()};
  auto& config{conf::ConfManager::Get()};
  const auto block_size{heap.GetBlockSize()};
  const auto saved_fiber_capacity{
      config.GetU32(conf::kCoreFiberFrameAllocatorBaseCapacity)};
  const auto saved_io_capacity{
      config.GetU32(conf::kCoreIOFrameAllocatorBaseCapacity)};
  const auto blocks_before{heap.GetStats().used_block_count};

  struct Allocations {
    usize initialized_blocks;
    usize fiber_blocks;
    bool did_allocate;
    usize remaining_blocks;
  };

  const auto run{[&](usize fiber_blocks, usize io_blocks) {
    config.SetU32(conf::kCoreFiberFrameAllocatorBaseCapacity,
                  static_cast<u32>(fiber_blocks * block_size - 1));
    config.SetU32(conf::kCoreIOFrameAllocatorBaseCapacity,
                  static_cast<u32>(io_blocks * block_size - 1));
    manager.Initialize();
    const auto initialized_blocks{heap.GetStats().used_block_count};

    // Request a full block to exercise the shared fiber stack.
    const auto* single{manager.GetFrameAllocator()->Allocate(block_size)};
    auto* double_frame{static_cast<frame::FiberDoubleFrameAllocator*>(
        manager.GetDoubleFrameAllocator())};
    const auto* first{double_frame->Allocate(block_size)};
    double_frame->SwapStacks();
    const auto* second{double_frame->Allocate(block_size)};
    double_frame->SwapStacks();
    const auto allocated_blocks{heap.GetStats().used_block_count};
    const bool did_allocate{single != nullptr && first != nullptr &&
                            second != nullptr};
    manager.Shutdown();

    return Allocations{initialized_blocks,
                       allocated_blocks - initialized_blocks, did_allocate,
                       heap.GetStats().used_block_count};
  }};

  const auto first{run(kFirstFiberBlocks, kFirstIoBlocks)};
  const auto second{run(kSecondFiberBlocks, kSecondIoBlocks)};
  config.SetU32(conf::kCoreFiberFrameAllocatorBaseCapacity,
                saved_fiber_capacity);
  config.SetU32(conf::kCoreIOFrameAllocatorBaseCapacity, saved_io_capacity);

  REQUIRE(first.did_allocate);
  REQUIRE(second.did_allocate);
  REQUIRE(first.fiber_blocks == kFrameStackCount * kFirstFiberBlocks);
  REQUIRE(second.fiber_blocks == kFrameStackCount * kSecondFiberBlocks);
  REQUIRE(second.initialized_blocks ==
          first.initialized_blocks + kFrameStackCount * kExtraIoBlocks *
                                         job::GetCurrentIOWorkerCount());
  REQUIRE(first.remaining_blocks == blocks_before);
  REQUIRE(second.remaining_blocks == blocks_before);
}
