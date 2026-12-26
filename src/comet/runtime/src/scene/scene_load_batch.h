// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SRC_SCENE_SCENE_LOAD_BATCH_H_
#define COMET_RUNTIME_SRC_SCENE_SCENE_LOAD_BATCH_H_

// External. ///////////////////////////////////////////////////////////////////
#include <atomic>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/array.h"
#include "comet/core/container/map.h"
#include "comet/core/job/job_utils.h"
#include "comet/core/job/scheduler.h"
#include "comet/core/math/math_scalar.h"

namespace comet {
namespace scene {
namespace internal {
// Jobs borrow the caller's stack. Each index owns its output and only the
// logic fiber may resize containers or publish results after the join.
template <typename Func>
bool RunSceneJobs(usize count, usize grain, const schar* label, const Func& run) {
  if (!count) return true;
  auto& scheduler{job::Scheduler::Get()};
  // Bound simultaneous resource buffers even on machines with many cores.
  constexpr usize kMaxWorkers{8};
  const auto limit{math::Min(kMaxWorkers, scheduler.GetFiberWorkerCount())};
  const auto workers{math::Min(limit, math::DivideRoundUp(count, grain))};
  if (workers <= 1) {
    for (usize i{0}; i < count; ++i)
      if (!run(i)) return false;
    return true;
  }

  struct Work {
    const Func& run;
    usize count;
    usize grain;
    std::atomic<usize> next{0};
    std::atomic<bool> failed{false};

    void Process() {
      while (!failed.load(std::memory_order_relaxed)) {
        const auto begin{next.fetch_add(grain, std::memory_order_relaxed)};
        if (begin >= count) return;
        const auto end{begin + math::Min(grain, count - begin)};
        for (auto i{begin}; i < end; ++i) {
          if (!run(i)) {
            failed.store(true, std::memory_order_relaxed);
            return;
          }
        }
      }
    }
  } work{run, count, grain};

  job::CounterGuard guard{};
  const auto job_descr{job::GenerateJobDescr(
      job::JobPriority::High,
      [](job::JobParamsHandle params) { static_cast<Work*>(params)->Process(); },
      &work, job::JobStackSize::Normal, guard.GetCounter(), label)};
  for (usize i{1}; i < workers; ++i) scheduler.Kick(job_descr);
  work.Process();
  guard.Wait();
  return !work.failed.load(std::memory_order_relaxed);
}

// All handlers contribute to one bounded batch. Requests borrow entries from
// finished maps until Run joins the workers, including on failure.
class SceneLoadBatch {
 public:
  explicit SceneLoadBatch(memory::Allocator& scratch) : requests_{&scratch} {}

  template <typename Handler, typename Entry>
  void Add(Handler& handler, Entry& entry) {
    requests_.PushLast(Request{
        &handler, &entry, [](void* owner, void* item) {
          auto& loader{*static_cast<Handler*>(owner)};
          auto& dependency{*static_cast<Entry*>(item)};
          auto& result{dependency.value};
          result.handle = loader.Load(dependency.key);
          if (!result.handle) return false;
          result.resource = loader.Get(result.handle);
          return result.resource != nullptr;
        }});
  }

  [[nodiscard]] bool Run() const {
    return RunSceneJobs(requests_.GetSize(), 1, "scene_load", [&](usize i) {
      const auto& request{requests_[i]};
      return request.load(request.handler, request.entry);
    });
  }

 private:
  struct Request {
    void* handler;
    void* entry;
    bool (*load)(void*, void*);
  };
  Array<Request> requests_;
};

// One temporary reference per distinct ID. Once loaded, mesh resolution
// reads immutable resources without a slot lock per instance.
template <typename Handler>
class SceneDependencies {
 public:
  using Id = typename Handler::Id;
  using Resource = typename Handler::ResourceType;

  explicit SceneDependencies(memory::Allocator& scratch) : entries_{&scratch} {}
  SceneDependencies(const SceneDependencies&) = delete;
  SceneDependencies& operator=(const SceneDependencies&) = delete;

  ~SceneDependencies() {
    for (const auto& entry : entries_) {
      if (entry.value.handle) handler_->Unload(entry.value.handle);
    }
  }

  void Add(Id id) { entries_.GetOrAdd(id); }

  void Queue(SceneLoadBatch& batch, Handler& handler) {
    handler_ = &handler;
    for (auto& entry : entries_) batch.Add(handler, entry);
  }

  const Resource& Get(Id id) const { return *entries_.Get(id).resource; }

 private:
  struct Entry {
    typename Handler::LoadedHandle handle{};
    const Resource* resource{nullptr};
  };
  Map<Id, Entry> entries_;
  Handler* handler_{nullptr};
};
}  // namespace internal
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SRC_SCENE_SCENE_LOAD_BATCH_H_
