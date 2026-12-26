// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SCENE_SCENE_COMPONENT_REGISTRY_H_
#define COMET_RUNTIME_SCENE_SCENE_COMPONENT_REGISTRY_H_

#include "comet/data/resource/prism/prism_resource.h"
#include "comet/data/resource/scene/scene_resource.h"
#include "comet/runtime/entity/entity_id.h"

namespace comet {
namespace scene {
// All views and decoded values are borrowed for this synchronous load.
// Attach must transfer any persistent state into ECS-owned storage.
struct SceneComponentContext {
  const resource::SceneResource& scene;
  u32 entity_index;
  // Number of entities with this component in the entire cooked scene.
  usize owner_count;

  [[nodiscard]] const resource::SceneResourceEntity& GetEntity() const {
    return scene.entities[entity_index];
  }
};

namespace internal {
class GameComponentHandler;

[[nodiscard]] bool ReportComponentError(
    const resource::SceneComponentTable& table, const schar* reason,
    u32 entity_index = resource::kSceneRootIndex);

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

  // Generated property checks run before Handler::Validate(context, value).
  // Both run before any entity is reserved.
  // Handler::Attach(context, entity, value) runs after the built-in handlers.
  // Both return bool. Failed attachments use the regular scene rollback.
  template <resource::PrismRecord T, typename Handler>
  [[nodiscard]] bool Register() {
    constexpr resource::ResourceTypeName name{
        reflection::ReflectionTraits<T>::kPrismName};
    if (!resource::IsValidGameComponentName(name.data(), name.size()) ||
        Find(name))
      return false;
    entries_.PushLast(Entry{name, &Prepare<T, Handler>});
    return true;
  }

  void SetReadLimits(resource::PrismReadLimits limits) { limits_ = limits; }

  void Clear() {
    entries_ = Array<Entry>{entries_.GetAllocator()};
    limits_ = {};
  }

 private:
  friend class internal::GameComponentHandler;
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
    if (!reader.ClaimCollection(indices.GetSize(), sizeof(T)))
      return internal::ReportComponentError(
          *table.source, "component storage limit exceeded");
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
      if (!serialization::Deserialize(reader, value))
        return internal::ReportComponentError(
            *table.source, "invalid component data", index);
      // Older reflected records can supply only the game handler.
      const char* invalid_property{nullptr};
      if constexpr (requires { ValidatePrism(value, &invalid_property); }) {
        if (!ValidatePrism(value, &invalid_property))
          return internal::ReportComponentError(
              *table.source, invalid_property, index);
      }
      const SceneComponentContext context{scene, index, indices.GetSize()};
      if (!Handler::Validate(context, static_cast<const T&>(value)))
        return internal::ReportComponentError(
            *table.source, "validation failed", index);
    }
    if (reader.GetRemainingSize() != 0)
      return internal::ReportComponentError(
          *table.source, "trailing component data");
    return true;
  }

  template <typename T, typename Handler>
  static bool Attach(
      const Table& table, const resource::SceneResource& scene,
      const Array<entity::EntityId>& entities) {
    const auto& values{*static_cast<const Array<T>*>(table.values)};
    for (usize i{0}; i < values.GetSize(); ++i) {
      const auto index{table.source->entity_indices[i]};
      const SceneComponentContext context{scene, index, values.GetSize()};
      if (!Handler::Attach(context, entities[index], values[i]))
        return internal::ReportComponentError(
            *table.source, "attachment failed", index);
    }
    return true;
  }

  Array<Entry> entries_{};
  resource::PrismReadLimits limits_{};
};
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SCENE_SCENE_COMPONENT_REGISTRY_H_
