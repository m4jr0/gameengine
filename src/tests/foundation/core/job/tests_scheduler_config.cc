// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/core/job/scheduler.h"
#include "comet/core/job/scheduler_config.h"
#include "comet/core/job/worker_context.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/job/job_utils.h"
#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/core/thread/thread_context.h"

TEST_CASE("Scheduler keeps a fiber worker when the thread budget runs out",
          "[comet::scheduler]") {
  using comet::job::internal::ResolveFiberWorkerCount;

  REQUIRE(ResolveFiberWorkerCount(0, 2, 0, false) == 1);
  REQUIRE(ResolveFiberWorkerCount(0, 2, 0, true) == 2);
  REQUIRE(ResolveFiberWorkerCount(1, 2, 0, false) == 1);
  REQUIRE(ResolveFiberWorkerCount(2, 2, 0, true) == 2);
  REQUIRE(ResolveFiberWorkerCount(8, 2, 0, true) == 6);
  REQUIRE(ResolveFiberWorkerCount(8, 2, 1, false) == 1);
  REQUIRE(ResolveFiberWorkerCount(8, 2, 1, true) == 2);
  REQUIRE(ResolveFiberWorkerCount(0, 2, 3, true) == 3);
}

TEST_CASE("The main-thread queue has a registered worker context",
          "[comet::scheduler]") {
  using namespace comet;

  thread_local bool is_test_worker_attached{false};

  memory::SystemAllocator allocator{};
  job::SchedulerConfig config{
      .worker_lifecycle = {
          .attach = [] { is_test_worker_attached = true; },
          .detach = [] { is_test_worker_attached = false; },
      },

      .allocators =
          {
              .job_queue_allocator = &allocator,
              .worker_allocator = &allocator,
              .fiber_queue_allocator = &allocator,
              .fiber_object_allocator = &allocator,
              .fiber_stack_allocator = &allocator,
              .fiber_life_cycle_allocator = &allocator,
              .counter_queue_allocator = &allocator,
              .counter_allocator = &allocator,
              .main_thread_queue_allocator = &allocator,
          },

      .job_queue_capacity = 32,
      .counter_count = 16,
      .large_fiber_count = 4,
      .gigantic_fiber_count = 2,
#ifdef COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT
      .external_library_fiber_count = 2,
#endif
      .forced_fiber_worker_count = 1,
      .forced_io_worker_count = 1,
      .is_main_thread_worker_disabled = true,

  };

  struct Result {
    bool bootstrap_saw_all_workers{false};
    bool main_job_saw_worker_context{false};
  } result;

  auto& scheduler{job::Scheduler::Get()};
  scheduler.Configure(config);
  config = {};

  scheduler.Initialize();

  scheduler.Run(job::GenerateJobDescr(
      job::JobPriority::High,
      [](job::JobParamsHandle handle) {
        auto& result{*static_cast<Result*>(handle)};

        result.bootstrap_saw_all_workers =
            job::GetCurrentFiberWorkerCount() == 2 &&
            job::GetCurrentIOWorkerCount() == 1;

        auto& scheduler{job::Scheduler::Get()};
        job::CounterGuard guard{};

        scheduler.KickOnMainThread(job::GenerateMainThreadJobDescr(
            [](job::MainThreadParamsHandle handle) {
              auto& result{*static_cast<Result*>(handle)};

              result.main_job_saw_worker_context =
                  thread::IsMainThread() && job::IsWorkerAttached() &&
                  job::IsFiberWorker() && job::GetWorkerTypeIndex() == 0 &&
                  is_test_worker_attached;
            },
            &result, guard.GetCounter()));

        guard.Wait();
        scheduler.RequestShutdown();
      },
      &result, job::JobStackSize::Large, nullptr, "test_main_thread_queue"));

  scheduler.Shutdown();

  REQUIRE(result.bootstrap_saw_all_workers);
  REQUIRE(result.main_job_saw_worker_context);
  REQUIRE_FALSE(job::IsWorkerAttached());
  REQUIRE_FALSE(is_test_worker_attached);
}
