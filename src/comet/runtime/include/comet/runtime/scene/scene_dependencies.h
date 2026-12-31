// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SCENE_SCENE_DEPENDENCIES_H_
#define COMET_RUNTIME_SCENE_SCENE_DEPENDENCIES_H_

// External. ///////////////////////////////////////////////////////////////////
#include <atomic>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/array.h"
#include "comet/core/container/map.h"

namespace comet {
namespace scene {
namespace internal {
template <typename... Handlers>
class ComponentHandlers;
}  // namespace internal

// All handlers contribute to one bounded batch. Requests borrow entries from
// finished maps until Run joins the workers, including on failure.
class SceneLoadBatch {
 public:
  SceneLoadBatch(const SceneLoadBatch&) = delete;
  SceneLoadBatch& operator=(const SceneLoadBatch&) = delete;

 private:
  template <typename...>
  friend class internal::ComponentHandlers;
  template <typename>
  friend class SceneDependencies;

  explicit SceneLoadBatch(memory::Allocator& scratch) : requests_{&scratch} {}
  [[nodiscard]] bool Run(const std::atomic_bool* cancelled) const;

  template <typename Handler, typename Entry>
  void Add(Handler& handler, Entry& entry) {
    const auto load{[](void* owner, void* item) {
      auto& loader{*static_cast<Handler*>(owner)};
      auto& dependency{*static_cast<Entry*>(item)};
      auto& result{dependency.value};
      result.handle = loader.Load(dependency.key);
      if (!result.handle) return false;
      result.resource = loader.Get(result.handle);
      return result.resource != nullptr;
    }};
    requests_.PushLast(Request{&handler, &entry, load});
  }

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

  // Queue freezes the map. Jobs borrow its entries until the batch joins.
  void Add(Id id) {
    COMET_ASSERT(!handler_, "SceneDependencies::Add", "already queued");
    if (!handler_) entries_.GetOrAdd(id);
  }

  void Queue(SceneLoadBatch& batch, Handler& handler) {
    COMET_ASSERT(!handler_, "SceneDependencies::Queue", "already queued");
    if (handler_) return;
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
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SCENE_SCENE_DEPENDENCIES_H_
