// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SCENE_SCENE_COMPONENT_CONTEXT_H_
#define COMET_RUNTIME_SCENE_SCENE_COMPONENT_CONTEXT_H_

#include "comet/core/reflection/reflection.h"
#include "comet/core/type_trait.h"
#include "comet/data/resource/prism/prism_resource.h"
#include "comet/data/resource/scene/scene_resource.h"

namespace comet {
namespace scene {
namespace internal {
struct PreparedTable;

// A matching Prism name alone cannot authorize a cast to a C++ type.
template <typename T>
inline constexpr u8 kComponentType{0};

// Resolve sparse built-in rows at compile time from the cooked schema.
template <typename T>
consteval auto GetSceneTableMember() {
  using Data = resource::SceneResourceData;
  Array<T> Data::* member{nullptr};
  reflection::ForEachProperty<Data>([&](const auto& property) {
    if constexpr (
        is_same_v<decltype(property.member), Array<T> Data::*> &&
        requires(const T& row) { row.entity_index; }) {
      member = property.member;
    }
  });
  return member;
}
}  // namespace internal

// Borrowed for validation and attachment only. The entity index is the
// cooked scene index, independent of any entity IDs assigned by the ECS.
struct SceneComponentContext {
  SceneComponentContext(
      const resource::SceneResource& resource, u32 index, usize count)
      : scene{resource}, entity_index{index}, owner_count{count} {}

  const resource::SceneResource& scene;
  u32 entity_index;
  // Number of owners of the current component across the whole scene.
  usize owner_count;

  [[nodiscard]] const resource::SceneResourceEntity& GetEntity() const {
    return scene.entities[entity_index];
  }

  template <resource::PrismRecord T>
  [[nodiscard]] const T* Find(u32 index) const {
    if (index >= scene.entities.GetSize()) return nullptr;
    constexpr auto member{internal::GetSceneTableMember<T>()};
    if constexpr (member != nullptr) {
      return resource::FindSceneComponent(scene.*member, index);
    } else {
      constexpr resource::ResourceTypeName name{
          reflection::ReflectionTraits<T>::kPrismName};
      usize row{0};
      const auto* values{
          FindGameValues(name, &internal::kComponentType<T>, index, row)};
      return values ? &(*static_cast<const Array<T>*>(values))[row] : nullptr;
    }
  }

  template <resource::PrismRecord T>
  [[nodiscard]] const T* Find() const {
    return Find<T>(entity_index);
  }

  template <resource::PrismRecord T>
  [[nodiscard]] bool Has() const {
    return Find<T>() != nullptr;
  }

 private:
  friend class SceneComponentRegistry;

  SceneComponentContext(
      const resource::SceneResource& resource, u32 index, usize count,
      const Array<internal::PreparedTable>& tables)
      : scene{resource},
        entity_index{index},
        owner_count{count},
        tables_{&tables} {}

  [[nodiscard]] const void* FindGameValues(
      resource::ResourceTypeName name, const void* type, u32 index,
      usize& row) const;

  const Array<internal::PreparedTable>* tables_{nullptr};
};

// Messages and related type names are borrowed string literals. Success
// carries no reason. Legacy predicates can continue to return bool.
struct ComponentValidationResult {
  const schar* reason{nullptr};
  const schar* related_component{nullptr};

  constexpr operator bool() const noexcept { return reason == nullptr; }
};

namespace internal {
constexpr ComponentValidationResult ToValidationResult(
    ComponentValidationResult result, const schar*) {
  return result;
}

constexpr ComponentValidationResult ToValidationResult(
    bool valid, const schar* failure) {
  return {valid ? nullptr : failure};
}
}  // namespace internal

// Handlers may declare a Relationships alias. Rules only inspect the
// decoded scene, so circular requirements need no dependency ordering.
// Inspect the required component in the same lookup when presence alone
// is insufficient (for example, when the owner needs the main camera).
template <resource::PrismRecord T, auto Check = nullptr>
struct RequireComponent {
  static ComponentValidationResult Validate(
      const SceneComponentContext& context) {
    const auto* value{context.Find<T>()};
    constexpr auto name{reflection::ReflectionTraits<T>::kPrismName};
    if (!value) return {"missing required component", name};
    if constexpr (!is_same_v<decltype(Check), decltype(nullptr)>) {
      auto result{internal::ToValidationResult(
          Check(*value), "required component check failed")};
      if (!result && !result.related_component) result.related_component = name;
      return result;
    }
    return {};
  }
};

template <resource::PrismRecord T>
struct ExcludeComponent {
  static ComponentValidationResult Validate(
      const SceneComponentContext& context) {
    if (!context.Has<T>()) return {};
    return {
        "excluded component present",
        reflection::ReflectionTraits<T>::kPrismName};
  }
};

struct SingleOwner {
  static ComponentValidationResult Validate(
      const SceneComponentContext& context) {
    if (context.owner_count == 1) return {};
    return {"expected exactly one component owner"};
  }
};

template <typename... Rules>
struct ComponentRelationships {
  static ComponentValidationResult Validate(
      const SceneComponentContext& context) {
    ComponentValidationResult result{};
    const auto check{[&](auto validation) {
      result = internal::ToValidationResult(
          validation, "component relationship failed");
      return static_cast<bool>(result);
    }};
    (void)(check(Rules::Validate(context)) && ...);
    return result;
  }
};
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SCENE_SCENE_COMPONENT_CONTEXT_H_
