// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SCENE_SCENE_COMPONENT_REGISTRY_H_
#define COMET_RUNTIME_SCENE_SCENE_COMPONENT_REGISTRY_H_

#include "comet/data/resource/prism/prism_resource.h"
#include "comet/data/resource/scene/scene_resource.h"
#include "comet/runtime/entity/entity_id.h"

namespace comet::scene {
// All views and decoded values are borrowed for this synchronous load.
// Attach must transfer any persistent state into ECS-owned storage.
struct SceneComponentContext {
  const resource::SceneResource& scene;
  u32 entity_index;

  [[nodiscard]] const resource::SceneResourceEntity& GetEntity() const {
    return scene.entities[entity_index];
  }
};

namespace internal {
class PreparedSceneComponents;

struct PreparedTable {
  const resource::SceneComponentTable* source{nullptr};
  void* values{nullptr};
  bool (*attach)(
      const PreparedTable&, const resource::SceneResource&,
      const Array<entity::EntityId>&){nullptr};
  void (*release)(void*, memory::Allocator&){nullptr};
};
}  // namespace internal

// Registrations belong to one game. No global type initialization or
// callbacks in the frame update. Names are compared in full, once per table.
class SceneComponentRegistry {
 public:
  explicit SceneComponentRegistry(memory::Allocator& allocator)
      : entries_{&allocator} {}
  SceneComponentRegistry(const SceneComponentRegistry&) = delete;
  SceneComponentRegistry& operator=(const SceneComponentRegistry&) = delete;

  // Handler::Validate(context, value) runs before any entity is reserved.
  // Handler::Attach(context, entity, value) runs after the built-in handlers.
  // Both return bool. Failed attachments use the regular scene rollback.
  template <resource::PrismRecord T, typename Handler>
  [[nodiscard]] bool Register() {
    constexpr resource::ResourceTypeName name{
        reflection::ReflectionTraits<T>::kPrismName};
    if (name.empty() || name.starts_with("comet.scene.") || Find(name))
      return false;
    entries_.PushLast(Entry{name, &Prepare<T, Handler>});
    return true;
  }

  void Clear() { entries_ = Array<Entry>{entries_.GetAllocator()}; }

 private:
  friend class internal::PreparedSceneComponents;
  using Table = internal::PreparedTable;
  struct Entry {
    resource::ResourceTypeName name{};
    bool (*prepare)(
        Table&, const resource::SceneResource&,
        serialization::BinaryReader&){nullptr};
  };

  [[nodiscard]] const Entry* Find(resource::ResourceTypeName name) const {
    for (const auto& entry : entries_)
      if (entry.name == name) return &entry;
    return nullptr;
  }

  template <typename T, typename Handler>
  static bool Prepare(
      Table& table, const resource::SceneResource& scene,
      serialization::BinaryReader& reader) {
    const auto& indices{table.source->entity_indices};
    if (!reader.ClaimCollection(indices.GetSize(), sizeof(T))) return false;
    auto* allocator{reader.GetAllocator()};
    auto* values{allocator->AllocateOneAndPopulate<Array<T>>(allocator)};
    table.values = values;
    table.release = [](void* ptr, memory::Allocator& scratch) {
      static_cast<Array<T>*>(ptr)->~Array();
      scratch.Deallocate(ptr);
    };
    table.attach = &Attach<T, Handler>;
    values->Reserve(indices.GetSize());
    for (const auto index : indices) {
      auto& value{values->EmplaceLast()};
      if (!serialization::Deserialize(reader, value)) return false;
      if (!Handler::Validate(
              SceneComponentContext{scene, index},
              static_cast<const T&>(value)))
        return false;
    }
    return reader.GetRemainingSize() == 0;
  }

  template <typename T, typename Handler>
  static bool Attach(
      const Table& table, const resource::SceneResource& scene,
      const Array<entity::EntityId>& entities) {
    const auto& values{*static_cast<const Array<T>*>(table.values)};
    for (usize i{0}; i < values.GetSize(); ++i) {
      const auto index{table.source->entity_indices[i]};
      if (!Handler::Attach(
              SceneComponentContext{scene, index}, entities[index], values[i]))
        return false;
    }
    return true;
  }

  Array<Entry> entries_{};
};
}  // namespace comet::scene

#endif  // COMET_RUNTIME_SCENE_SCENE_COMPONENT_REGISTRY_H_
