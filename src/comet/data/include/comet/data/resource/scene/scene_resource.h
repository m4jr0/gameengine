// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_SCENE_SCENE_RESOURCE_H_
#define COMET_DATA_RESOURCE_SCENE_SCENE_RESOURCE_H_

#include "comet/core/algorithm/search.h"
#include "comet/data/resource/model/model_resource.h"
#include "comet/data/resource/scene/scene_data.h"
#include "comet/data/scene/scene_document.h"
#include "comet/data/scene/scene_validation.h"

namespace comet {
namespace resource {
struct SceneResourceTag {};
using SceneResourceId = ResourceIdT<SceneResourceTag>;
inline constexpr u32 kSceneRootIndex{kU32Max};
using scene::kMaxSceneEntityCount;

[[nodiscard]] inline ResourceTypeName GetComponentName(
    const SceneComponentTable& table) {
  if (table.type_name.IsEmpty()) return {};

  return {
      reinterpret_cast<const schar*>(table.type_name.GetData()),
      table.type_name.GetSize()};
}

struct SceneResource : Resource, SceneResourceData {
  using Id = SceneResourceId;
  using TypeId = ResourceTypeId;
  using TypeName = ResourceTypeName;
  static constexpr TypeName kResourceTypeName{"scene"};
  static const TypeId kResourceTypeId;

  [[nodiscard]] Id GetId() const noexcept { return Id{id}; }
};

template <typename Row>
[[nodiscard]] const Row* FindSceneComponent(
    const Array<Row>& table, u32 entity_index) noexcept {
  const auto index{LowerBoundIndex(
      table, entity_index,
      [](const Row& row, u32 key) { return row.entity_index < key; })};

  if (index == table.GetSize() || table[index].entity_index != entity_index) {
    return nullptr;
  }

  return &table[index];
}

inline constexpr schar kBuiltInComponentPrefix[]{"comet.scene."};

// Component names are length-delimited. No trailing null is required.
[[nodiscard]] bool IsValidGameComponentName(const schar* name, usize length);

[[nodiscard]] bool ValidateSceneResource(
    const SceneResource& resource, memory::Allocator* scratch_allocator);

// The return value covers the whole cook. The optional validation result
// reports only document errors and is reset on every call.
[[nodiscard]] bool CookSceneResource(
    const scene::SceneDocument& document, SceneResourceId id,
    memory::Allocator* allocator, SceneResource& resource,
    scene::SceneValidationResult* validation = nullptr,
    prism::ValidationDiagnostic* diagnostic = nullptr);

[[nodiscard]] ResourceFile PackSceneResource(
    const SceneResource& resource, memory::Allocator* allocator);
[[nodiscard]] bool TryUnpackSceneResource(
    const ResourceFile& file, memory::Allocator* scratch_allocator,
    memory::Allocator* payload_allocator, SceneResource& resource);

[[nodiscard]] inline bool TryUnpackSceneResource(
    const ResourceFile& file, memory::Allocator* allocator,
    SceneResource& resource) {
  return TryUnpackSceneResource(file, allocator, allocator, resource);
}
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_SCENE_SCENE_RESOURCE_H_
