// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_core_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/core/job/scheduler.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <thread>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/fiber/fiber.h"
#include "comet/core/fiber/fiber_context.h"
#include "comet/core/fiber/fiber_life_cycle.h"
#include "comet/core/fiber/fiber_utils.h"
#include "comet/core/job/job_label.h"
#include "comet/core/thread/thread_context.h"
#include "comet/core/time/chrono.h"
#include "comet/core/type_trait.h"

namespace comet {
namespace job {
namespace {
struct IdleWaitState {
  std::atomic<u64> generation{0};
  std::mutex mutex;
  std::condition_variable wakeup;
};

IdleWaitState* GetIdleWaitState() {
  static const bool enabled{[] {
#ifdef _MSC_VER
    char* value{nullptr};
    if (_dupenv_s(&value, nullptr, "COMET_PERF_IDLE_WAIT") != 0) {
      return false;
    }
#else
    const auto* value{std::getenv("COMET_PERF_IDLE_WAIT")};
#endif  // _MSC_VER
    const bool is_enabled{value != nullptr && value[0] == '1' &&
                          value[1] == '\0'};
#ifdef _MSC_VER
    std::free(value);
#endif  // _MSC_VER
    return is_enabled;
  }()};

  if (!enabled) {
    return nullptr;
  }

  static IdleWaitState state{};
  return &state;
}
}  // namespace

void Scheduler::NotifyFiberWorkers(bool wake_all) {
  auto* state{GetIdleWaitState()};

  if (state == nullptr) {
    return;
  }

  {
    // Pair publication with the check-and-sleep under the same mutex.
    const std::lock_guard lock{state->mutex};
    state->generation.fetch_add(1, std::memory_order_release);
  }

  if (wake_all) {
    state->wakeup.notify_all();
  } else {
    state->wakeup.notify_one();
  }
}
void Scheduler::Work(Worker* worker, WorkFunc work_func) {
  COMET_ASSERT(worker != nullptr, "Scheduler::Work", "worker is null");
  COMET_ASSERT(work_func != nullptr, "Scheduler::Work",
               "work function is null");

  worker->Attach();
  (this->*work_func)();
  worker->Detach();
}

void Scheduler::WorkOnFibers() {
  // The queues belong to each fiber worker, not to the scheduler's caller.
  auto& life_cycle{fiber::FiberLifeCycleHandler::Get()};
  life_cycle.AttachAllocator(config_->allocators.fiber_life_cycle_allocator,
                            config_->fiber_life_cycle_queue_capacity);
  life_cycle.Initialize();

  time::Chrono chrono{};
  chrono.Start(config_->promotion_interval);

#ifdef COMET_ALLOW_WORKER_SLEEP
  constexpr usize kIdleYieldCount{64};
  constexpr auto kIdleSleepDuration{std::chrono::nanoseconds{500}};
  usize idle_count{0};
#endif  // COMET_ALLOW_WORKER_SLEEP

  auto* idle_wait{GetIdleWaitState()};
  constexpr usize kIdleSpinCount{64};
  constexpr auto kIdleWaitTimeout{std::chrono::milliseconds{1}};
  usize idle_spins{0};

  while (!is_shutdown_required_.load(std::memory_order_relaxed)) {
    // Take the snapshot BEFORE polling. An enqueue between the poll and
    // parking must invalidate it, even if no worker is waiting yet.
    const auto should_wait{idle_wait != nullptr && idle_spins >= kIdleSpinCount};
    const auto observed_generation{
        should_wait ? idle_wait->generation.load(std::memory_order_acquire) : 0};
    if (chrono.IsFinished()) {
      PromoteJobs();
      chrono.Restart();
    }

    const auto resumed{CleanCompletedAndTryResumeNext()};

    JobDescr job_descr{};
    fiber::Fiber* fiber{nullptr};

    if (!TryAcquireRunnableJob(job_descr, fiber)) {
      const auto resumed_after_poll{CleanCompletedAndTryResumeNext()};

      if (idle_wait != nullptr) {
        // Yielded fibers live on this worker, and may be the only pending
        // work (e.g. counter waiters). Never park a worker while resuming one.
        if (resumed || resumed_after_poll) {
          idle_spins = 0;
        } else if (should_wait) {
          std::unique_lock lock{idle_wait->mutex};
          // The timeout is a fallback for existing scheduler maintenance and
          // readiness changes that do not enqueue a new job.
          idle_wait->wakeup.wait_for(lock, kIdleWaitTimeout, [&] {
            return is_shutdown_required_.load(std::memory_order_acquire) ||
                   idle_wait->generation.load(std::memory_order_relaxed) !=
                       observed_generation;
          });
          idle_spins = 0;
        } else {
          ++idle_spins;
        }

        continue;
      }

#ifdef COMET_ALLOW_WORKER_SLEEP
      if (idle_count < kIdleYieldCount) {
        ++idle_count;
      } else {
        std::this_thread::sleep_for(kIdleSleepDuration);
        idle_count = 0;
      }
#endif  // COMET_ALLOW_WORKER_SLEEP

      continue;
    }

#ifdef COMET_ALLOW_WORKER_SLEEP
    idle_count = 0;
#endif  // COMET_ALLOW_WORKER_SLEEP

    idle_spins = 0;
    fiber->Attach(job_descr.entry_point, job_descr.params_handle, OnFiberEnd,
                  job_descr.counter
#ifdef COMET_FIBER_DEBUG_LABEL
                  ,
                  job_descr.debug_label
#endif  // COMET_FIBER_DEBUG_LABEL
    );

    fiber::internal::RunOrResume(fiber);
    CleanCompletedAndTryResumeNext();
  }

  life_cycle.Shutdown();
  life_cycle.DetachAllocator();
}

void Scheduler::WorkOnIO() {
  while (true) {
    io_worker_wakeup_.acquire();

    if (is_shutdown_required_.load(std::memory_order_acquire)) {
      break;
    }

    for (;;) {
      const auto job_box{io_queue_.TryPop()};

      if (!job_box.has_value()) {
        break;
      }

      auto& job{job_box.value()};
      job.entry_point(job.params_handle);

      if (job.counter != nullptr) {
        job.counter->Decrement();
      }
    }
  }
}

internal::FiberPool* Scheduler::ResolveFiberPool(const JobDescr& job_descr) {
  internal::FiberPool* fibers{nullptr};

  switch (job_descr.stack_size) {
    case JobStackSize::Normal:
      fibers = &large_stack_fibers_;
      break;

    case JobStackSize::Large:
      fibers = &gigantic_stack_fibers_;
      break;

#ifdef COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT
    case JobStackSize::ExternalLibrary:
      fibers = &external_library_stack_fibers_;
      break;
#endif  // COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT

    default:
      COMET_ASSERT(false, "Scheduler::ResolveFiberPool",
                   "job stack size is invalid", "stack_size",
                   GetJobStackSizeLabel(job_descr.stack_size),
                   "stack_size_value", ToUnderlying(job_descr.stack_size));
      break;
  }

  return fibers;
}

bool Scheduler::CleanCompletedAndTryResumeNext() {
  fiber::Fiber* completed_fiber{nullptr};
  auto& life_cycle_handler{fiber::FiberLifeCycleHandler::Get()};

  while ((completed_fiber = life_cycle_handler.TryGetCompleted()) != nullptr) {
    internal::FiberPool* fibers{nullptr};

    switch (completed_fiber->GetStackCapacity()) {
      case fiber::kLargeStackSize:
        fibers = &large_stack_fibers_;
        break;

      case fiber::kGiganticStackSize:
        fibers = &gigantic_stack_fibers_;
        break;

#ifdef COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT
      case fiber::kNormalExternalLibraryStackSize:
        fibers = &external_library_stack_fibers_;
        break;
#endif  // COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT

      default:
        COMET_ASSERT(false, "Scheduler::CleanCompletedAndTryResumeNext",
                     "fiber stack capacity is invalid", "stack_capacity",
                     completed_fiber->GetStackCapacity());
        break;
    }

    fibers->Push(completed_fiber);
  }

  auto* sleeping_fiber{life_cycle_handler.TryWakingUp()};

  if (sleeping_fiber == nullptr) {
    return false;
  }

  fiber::internal::RunOrResume(sleeping_fiber);
  return true;
}

void Scheduler::OnFiberEnd(fiber::Fiber* fiber, void* data) {
  auto* counter{static_cast<Counter*>(data)};

  fiber->Detach();
  fiber::FiberLifeCycleHandler::Get().PutToCompleted(fiber);

  if (counter != nullptr) {
    counter->Decrement();
  }

  fiber::internal::ResumeWorker();
}

void Scheduler::PromoteJobs() {
  auto job_box{normal_priority_queue_.TryPop()};

  while (job_box.has_value()) {
    while (!high_priority_queue_.TryPush(std::move(job_box.value()))) {
      fiber::Yield();
    }

    job_box = normal_priority_queue_.TryPop();
  }

  job_box = low_priority_queue_.TryPop();

  while (job_box.has_value()) {
    while (!normal_priority_queue_.TryPush(std::move(job_box.value()))) {
      fiber::Yield();
    }

    job_box = low_priority_queue_.TryPop();
  }
}

void Scheduler::WorkFromMainThread() {
  while (!is_shutdown_required_.load(std::memory_order_relaxed)) {
    const auto job_box{main_thread_queue_.TryPop()};

    if (!job_box.has_value()) {
      thread::Yield();
      continue;
    }

    auto& job{job_box.value()};
    job.entry_point(job.params_handle);

    if (job.counter != nullptr) {
      job.counter->Decrement();
    }
  }
}
}  // namespace job
}  // namespace comet