// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SCENE_SCENE_COMPONENT_REGISTRY_H_
#define COMET_RUNTIME_SCENE_SCENE_COMPONENT_REGISTRY_H_

// External. ///////////////////////////////////////////////////////////////////
#include "prism/validation.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/scene/scene_component_context.h"
#include "comet/runtime/scene/scene_dependencies.h"

namespace comet {
namespace scene {
namespace internal {
class GameComponentHandler;

[[nodiscard]] bool ReportComponentError(
    const resource::SceneComponentTable& table, const schar* reason);
[[nodiscard]] bool ReportComponentError(
    const resource::SceneComponentTable& table,
    const resource::SceneResource& scene, u32 index,
    ComponentValidationResult failure);

[[nodiscard]] bool ReportPrismError(
    const resource::SceneComponentTable& table,
    const resource::SceneResource& scene, u32 index,
    const prism::ValidationDiagnostic& diagnostic);

struct PreparedTable {
  const resource::SceneComponentTable* source{nullptr};
  void* state{nullptr};
  const void* values{nullptr};
  bool scheduled{false};
  bool (*ready)(const Array<PreparedTable>&){nullptr};
  void (*collect)(void*, SceneLoadBatch&){nullptr};
  bool (*prepare)(void*){nullptr};
  const void* type{nullptr};
  bool (*validate)(
      const PreparedTable&, const resource::SceneResource&,
      const Array<PreparedTable>&){nullptr};
  bool (*attach)(
      const PreparedTable&, const resource::SceneResource&,
      const Array<PreparedTable>&, const Array<entity::EntityId>&){nullptr};
  void (*release)(void*, memory::Allocator&){nullptr};
};
}  // namespace internal

// Order participating game tables without requiring their presence.
// Use RequireComponent for a same-entity requirement.
template <resource::PrismRecord... Types>
struct After {
  static bool Ready(const Array<internal::PreparedTable>& tables) {
    const auto ready{[&](const void* type) {
      for (const auto& table : tables) {
        if (table.type == type) return table.scheduled;
      }
      return true;
    }};
    return (ready(&internal::kComponentType<Types>) && ...);
  }
};

// Registrations belong to one game. No global type initialization or
// callbacks in the frame update.
class SceneComponentRegistry {
 public:
  explicit SceneComponentRegistry(memory::Allocator& allocator)
      : entries_{&allocator} {}
  SceneComponentRegistry(const SceneComponentRegistry&) = delete;
  SceneComponentRegistry& operator=(const SceneComponentRegistry&) = delete;

  // Decode and check all properties before inspecting relationships.
  // Optional Relationships and Validate run before resource collection.
  // One handler per table per load. It may take memory::Allocator& and
  // implement Collect(values, batch), Prepare(values) and a destructor.
  // Attach(context, entity, value) runs after built-ins. Declare
  // using After = scene::After<...> to order collection, preparation and
  // attachment.
  template <resource::PrismRecord T, typename Handler>
  [[nodiscard]] bool Register() {
    constexpr resource::ResourceTypeName name{
        reflection::ReflectionTraits<T>::kPrismName};
    if (!resource::IsValidGameComponentName(name.data(), name.size()) ||
        Find(name))
      return false;
    entries_.PushLast(Entry{name, &Decode<T, Handler>});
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
    bool (*decode)(Table&, const resource::SceneResource&,
                   serialization::BinaryReader&){nullptr};
  };

  [[nodiscard]] const Entry* Find(resource::ResourceTypeName name) const {
    for (const auto& entry : entries_)
      if (entry.name == name) return &entry;
    return nullptr;
  }

  template <typename T, typename Handler>
  struct State {
    explicit State(memory::Allocator* allocator)
        requires requires { Handler{*allocator}; }
        : values{allocator}, handler{*allocator} {}
    explicit State(memory::Allocator* allocator) : values{allocator}, handler{} {}

    Array<T> values;
    Handler handler;
  };

  template <typename T, typename Handler>
  static void Bind(Table& table, memory::Allocator& allocator) {
    using Storage = State<T, Handler>;
    auto* state{allocator.AllocateOneAndPopulate<Storage>(&allocator)};
    table.state = state;
    table.values = &state->values;
    table.type = &internal::kComponentType<T>;
    table.validate = &Validate<T, Handler>;
    table.attach = &Attach<T, Handler>;
    table.release = [](void* ptr, memory::Allocator& scratch) {
      static_cast<Storage*>(ptr)->~Storage();
      scratch.Deallocate(ptr);
    };
    if constexpr (requires { typename Handler::After; }) {
      table.ready = &Handler::After::Ready;
    }
    if constexpr (requires { &Handler::Collect; }) {
      table.collect = [](void* ptr, SceneLoadBatch& batch) {
        auto& data{*static_cast<Storage*>(ptr)};
        const auto& values{data.values};
        data.handler.Collect(values, batch);
      };
    }
    if constexpr (requires { &Handler::Prepare; }) {
      table.prepare = [](void* ptr) -> bool {
        auto& data{*static_cast<Storage*>(ptr)};
        const auto& values{data.values};
        return data.handler.Prepare(values);
      };
    }
  }

  template <typename T, typename Handler>
  static bool Decode(Table& table, const resource::SceneResource& scene,
                     serialization::BinaryReader& reader) {
    const auto& indices{table.source->entity_indices};
    if (!reader.ClaimCollection(indices.GetSize(), sizeof(T)))
      return internal::ReportComponentError(
          *table.source, "component storage limit exceeded");
    Bind<T, Handler>(table, *reader.GetAllocator());
    auto& values{static_cast<State<T, Handler>*>(table.state)->values};
    values.Reserve(indices.GetSize());
    prism::ValidationDiagnostic diagnostic{};
    for (const auto index : indices) {
      auto& value{values.EmplaceLast()};
      if (!serialization::Deserialize(reader, value))
        return internal::ReportComponentError(
            *table.source, scene, index, {"invalid component data"});
      // Older reflected records can supply only the game handler.
      const char* invalid_property{nullptr};
      if constexpr (requires { ValidatePrism(value, diagnostic); }) {
        if (!ValidatePrism(value, diagnostic)) {
          return internal::ReportPrismError(
              *table.source, scene, index, diagnostic);
        }
      } else if constexpr (requires {
                             ValidatePrism(value, &invalid_property);
                           }) {
        if (!ValidatePrism(value, &invalid_property))
          return internal::ReportComponentError(
              *table.source, scene, index, {invalid_property});
      }
    }
    if (reader.GetRemainingSize() != 0)
      return internal::ReportComponentError(
          *table.source, "trailing component data");
    return true;
  }

  template <typename T, typename Handler>
  static ComponentValidationResult Check(
      const SceneComponentContext& context, const T& value) {
    constexpr bool has_rules{requires { typename Handler::Relationships; }};
    if constexpr (has_rules) {
      const auto result{internal::ToValidationResult(
          Handler::Relationships::Validate(context),
          "component relationship failed")};
      if (!result) return result;
    }

    if constexpr (requires { Handler::Validate(context, value); }) {
      return internal::ToValidationResult(
          Handler::Validate(context, value), "component validation failed");
    } else {
      static_assert(!requires { &Handler::Validate; },
                    "expected static Validate(context, value)");
      return {};
    }
  }

  template <typename T, typename Handler>
  static bool Validate(
      const Table& table, const resource::SceneResource& scene,
      const Array<Table>& tables) {
    const auto& values{*static_cast<const Array<T>*>(table.values)};
    for (usize i{0}; i < values.GetSize(); ++i) {
      const auto index{table.source->entity_indices[i]};
      const SceneComponentContext context{scene, index, values.GetSize(), tables};
      const auto result{Check<T, Handler>(context, values[i])};
      if (!result)
        return internal::ReportComponentError(*table.source, scene, index, result);
    }
    return true;
  }

  template <typename T, typename Handler>
  static bool Attach(
      const Table& table, const resource::SceneResource& scene,
      const Array<Table>& tables, const Array<entity::EntityId>& entities) {
    auto& handler{static_cast<State<T, Handler>*>(table.state)->handler};
    const auto& values{*static_cast<const Array<T>*>(table.values)};
    for (usize i{0}; i < values.GetSize(); ++i) {
      const auto index{table.source->entity_indices[i]};
      const SceneComponentContext context{scene, index, values.GetSize(), tables};
      if (!handler.Attach(context, entities[index], values[i]))
        return internal::ReportComponentError(
            *table.source, scene, index, {"attachment failed"});
    }
    return true;
  }

  Array<Entry> entries_{};
  resource::PrismReadLimits limits_{};
};
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SCENE_SCENE_COMPONENT_REGISTRY_H_
