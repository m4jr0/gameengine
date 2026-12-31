// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "tests_pch.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include "catch2/catch_session.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/id/string_id.h"
#include "comet/core/job/job_utils.h"
#include "comet/core/job/scheduler.h"
#include "comet/core/logger/logging.h"
#include "comet/core/memory/allocator/default_allocator.h"
#include "comet/core/memory/allocator/scratch_allocator.h"
#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/core/thread/thread.h"
#include "comet/runtime/conf/conf_manager.h"
#include "comet/runtime/conf/config_keys.h"
#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/event/event_manager.h"
#include "comet/runtime/frame/frame_allocator.h"
#ifdef COMET_TEST_GAME_FRAMES
#include "comet/runtime/frame/frame_manager.h"
#include "engine/test_allocator.h"
#endif  // COMET_TEST_GAME_FRAMES
#include "comet/runtime/memory/allocation_tracking.h"
#include "comet/runtime/memory/tagged_heap.h"

namespace {
// Keep the test runner on a fiber so ECS tests can yield and wait for jobs.
struct TestRun {
  Catch::Session* session;
  int result{EXIT_FAILURE};
};
}  // namespace

int main(int argc, char** argv) {
  Catch::Session session;
  if (const auto result{session.applyCommandLine(argc, argv)}; result != 0) {
    return result;
  }

  using namespace comet;
#ifdef COMET_TEST_GAME_FRAMES
  comettests::TestAllocator allocator{};
#else
  memory::SystemAllocator allocator{};
#endif  // COMET_TEST_GAME_FRAMES
  thread::Thread::AttachMainThread();
  COMET_INITIALIZE_ALLOCATION_TRACKING();
  COMET_LOG_INITIALIZE();
  memory::AttachDefaultAllocator(&allocator);
  stringid::InitializeLabels(allocator);

  auto& config{conf::ConfManager::Get()};
  config.Initialize();
  config.SetU64(conf::kCoreTaggedHeapCapacity, 256 * 1024 * 1024);
  memory::TaggedHeap::Get().Initialize();

  const job::SchedulerConfig scheduler_config{
      .worker_lifecycle = {
          .attach =
              [] {
#ifdef COMET_TEST_GAME_FRAMES
                // Match the engine's frame lifetime for repeated game loads.
                auto& frames{frame::FrameManager::Get()};
                frame::AttachFrameAllocator(frames.GetFrameAllocator());
                memory::AttachScratchAllocator(frames.GetFrameAllocator());
                frame::AttachDoubleFrameAllocator(frames.GetDoubleFrameAllocator());
#else
                auto* scratch{&memory::GetDefaultAllocator()};
                frame::AttachFrameAllocator(scratch);
                frame::AttachDoubleFrameAllocator(scratch);
#endif  // COMET_TEST_GAME_FRAMES
              },
          .detach =
              [] {
#ifdef COMET_TEST_GAME_FRAMES
                memory::DetachScratchAllocator();
#endif  // COMET_TEST_GAME_FRAMES
                frame::DetachDoubleFrameAllocator();
                frame::DetachFrameAllocator();
              },
      },
      .allocators = {&allocator, &allocator, &allocator, &allocator, &allocator,
                     &allocator, &allocator, &allocator, &allocator},
      .job_queue_capacity = 1024,
      .counter_count = 256,
      .large_fiber_count = 32,
      .gigantic_fiber_count = 4,
      .external_library_fiber_count = 2,
      .forced_fiber_worker_count = 3,
      .forced_io_worker_count = 1,
  };
  auto& scheduler{job::Scheduler::Get()};
  scheduler.Configure(scheduler_config);
  scheduler.Initialize();

  TestRun run{&session};
  scheduler.Run(job::GenerateJobDescr(
      job::JobPriority::High,
      [](job::JobParamsHandle handle) {
        auto& test{*static_cast<TestRun*>(handle)};
        auto& events{event::EventManager::Get()};
        auto& entities{entity::EntityManager::Get()};
        events.Initialize();
        entities.Initialize();
        test.result = test.session->run();
        entities.Shutdown();
        events.Shutdown();
        job::Scheduler::Get().RequestShutdown();
      },
      &run, job::JobStackSize::ExternalLibrary, nullptr, "engine_tests"));
  scheduler.Shutdown();

  memory::TaggedHeap::Get().Destroy();
  config.Shutdown();
  memory::DetachDefaultAllocator();
  COMET_LOG_DESTROY();
  COMET_STRING_ID_DESTROY();
  COMET_DESTROY_ALLOCATION_TRACKING();
  thread::Thread::DetachMainThread();
  return run.result;
}
