// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet/data/resource/scene/scene_resource.h"

#include "comet/core/algorithm/sort.h"
#include "comet/core/container/map.h"
#include "comet/core/math/geometry.h"
#include "comet/core/math/math_scalar.h"
#include "comet/data/resource/prism/prism_resource.h"
#include "comet/data/scene/scene_validation.h"
#include "comet_data_pch.h"

namespace comet {
namespace resource {
const SceneResource::TypeId SceneResource::kResourceTypeId{
    COMET_STRING_ID(kResourceTypeName.data())};

namespace {
template <typename Scene, typename Visit>
bool VisitComponents(Scene& scene, Visit visit) {
  bool valid{true};

  reflection::ForEachProperty<SceneResourceData>([&](const auto& property) {
    auto& table{scene.*property.member};
    if constexpr (requires { table[0].entity_index; }) {
      valid = valid && visit(table);
    }
  });

  return valid;
}

template <typename T, typename Index>
bool ValidateOwners(const Array<T>& rows, usize count, Index index) {
  if (rows.GetSize() > count) return false;

  for (usize i{0}; i < rows.GetSize(); ++i) {
    if (index(rows[i]) >= count) return false;
    if (i && index(rows[i - 1]) >= index(rows[i])) return false;
  }

  return true;
}

bool ValidateTables(const SceneResource& scene) {
  const auto count{scene.entities.GetSize()};
  ResourceTypeName previous{};

  for (const auto& table : scene.components) {
    const auto name{GetComponentName(table)};
    if (name <= previous ||
        name.find('\0') != ResourceTypeName::npos ||
        name.starts_with("comet.scene.") ||
        table.entity_indices.IsEmpty()) {
      return false;
    }

    if (!ValidateOwners(
            table.entity_indices, count, [](u32 index) { return index; })) {
      return false;
    }

    previous = name;
  }

  return VisitComponents(scene, [count](const auto& table) {
    return ValidateOwners(
        table, count, [](const auto& row) { return row.entity_index; });
  });
}

template <typename T>
void OrderRows(Array<T>& table) {
  if (table.GetSize() < 2) return;

  Sort(
      table.GetData(), table.GetData() + table.GetSize(),
      [](const T& a, const T& b) { return a.entity_index < b.entity_index; });
}

bool ValidateViews(
    const SceneResource& resource, memory::Allocator* allocator) {
  bool has_main{false};

  for (const auto& row : resource.lights) {
    if (!scene::IsValidSceneLight(row.data)) return false;
  }

  for (const auto& row : resource.cameras) {
    if (!scene::IsValidSceneCamera(row.data) ||
        (row.data.is_main && has_main)) {
      return false;
    }

    has_main |= row.data.is_main;
  }

  if (resource.lights.IsEmpty() && resource.cameras.IsEmpty()) {
    return true;
  }

  Array<math::Mat4> globals{allocator};
  globals.Reserve(resource.entities.GetSize());

  for (const auto& entry : resource.entities) {
    const auto local{math::ComposeTransform(
        entry.transform.position, entry.transform.rotation,
        entry.transform.scale)};

    globals.PushLast(
        entry.parent_index == kSceneRootIndex
            ? local
            : globals[entry.parent_index] * local);
  }

  for (const auto& entry : resource.lights) {
    if (!math::HasValidForwardAxis(globals[entry.entity_index])) {
      return false;
    }
  }

  for (const auto& entry : resource.cameras) {
    if (!math::HasProperRotationBasis(globals[entry.entity_index])) {
      return false;
    }
  }

  return true;
}

bool ValidateScene(
    const SceneResource& resource, memory::Allocator* allocator) {
  const auto& entities{resource.entities};
  const auto count{entities.GetSize()};
  if (count > kMaxSceneEntityCount) return false;

  Map<scene::SceneEntityId, bool> ids{allocator};
  if (count) ids.Reserve(count);

  for (usize i{0}; i < count; ++i) {
    const auto& entity{entities[i]};

    if ((entity.parent_index != kSceneRootIndex && entity.parent_index >= i) ||
        !scene::IsValid(entity.id) ||
        ids.TryGet(entity.id) ||
        !scene::IsValidSceneTransform(entity.transform)) {
      return false;
    }

    ids.Set(entity.id, true);
  }

  if (!ValidateTables(resource)) return false;

  // Geometry roles are mutually exclusive. Animation belongs to a skeleton,
  // and a mesh can reference any skeleton, including a later entity.
  Array<u8> occupied{allocator};
  occupied.Resize(count);

  const auto claim{[&](u32 index) {
    if (occupied[index]) return false;
    occupied[index] = 1;
    return true;
  }};

  for (const auto& row : resource.static_models) {
    if (!claim(row.entity_index) || !row.model_id) return false;
  }

  for (const auto& row : resource.meshes) {
    if (!claim(row.entity_index) ||
        !row.model_id ||
        !IsValidMeshSubassetId(row.mesh_id)) {
      return false;
    }
  }

  for (const auto& row : resource.skeletons) {
    if (!claim(row.entity_index) || !row.skeleton_id) return false;
  }

  for (const auto& row : resource.skinned_meshes) {
    if (!claim(row.entity_index) ||
        !row.model_id ||
        !IsValidMeshSubassetId(row.mesh_id) ||
        !FindSceneComponent(resource.skeletons, row.skeleton_index)) {
      return false;
    }
  }

  for (const auto& row : resource.animations) {
    if (!FindSceneComponent(resource.skeletons, row.entity_index) ||
        !row.clip_id ||
        !math::IsFinite(row.speed) ||
        row.speed < 0.0f ||
        row.loop_mode > 2) {
      return false;
    }
  }

  return ValidateViews(resource, allocator);
}

template <typename T>
void PublishRows(
    Array<T>& target, Array<T>& source, memory::Allocator* allocator) {
  if (source.GetAllocator() == allocator) {
    target = std::move(source);
  } else {
    target = Array<T>{allocator};
    if (!source.IsEmpty()) target.PushFromRange(source);
  }
}

// Never let an inner array retain the scratch allocator after publication.
void PublishRows(
    Array<SceneComponentTable>& target, Array<SceneComponentTable>& source,
    memory::Allocator* allocator) {
  if (source.GetAllocator() == allocator) {
    target = std::move(source);
    return;
  }

  target =
      Array<SceneComponentTable>::WithCapacity(allocator, source.GetSize());

  for (auto& table : source) {
    auto& out{target.EmplaceLast()};
    PublishRows(out.type_name, table.type_name, allocator);
    PublishRows(out.entity_indices, table.entity_indices, allocator);
    PublishRows(out.data, table.data, allocator);
  }
}

void Publish(
    SceneResource& target, SceneResource& source, memory::Allocator* allocator,
    RawResourceId id) {
  reflection::ForEachProperty<SceneResourceData>([&](const auto& property) {
    PublishRows(target.*property.member, source.*property.member, allocator);
  });

  target.id = id;
  target.type_id = SceneResource::kResourceTypeId;
}

SceneResource MakeScene(memory::Allocator* allocator) {
  SceneResource scene{};
  reflection::ForEachProperty<SceneResourceData>([&](const auto& property) {
    auto& table{scene.*property.member};
    table = remove_cvref_t<decltype(table)>{allocator};
  });

  return scene;
}

using SceneIndices = Map<scene::SceneEntityId, u32>;

void CookHierarchy(
    const scene::SceneDocument& document, memory::Allocator* allocator,
    SceneIndices& indices, Array<SceneResourceEntity>& cooked) {
  if (!document.entities.IsEmpty()) {
    indices.Reserve(document.entities.GetSize());
  }

  Array<SceneResourceEntity> source{allocator};
  source.Resize(document.entities.GetSize());

  for (u32 i{0}; i < source.GetSize(); ++i) {
    source[i].id = document.entities[i].id;
    indices.Set(source[i].id, i);
  }

  for (u32 i{0}; i < source.GetSize(); ++i) {
    const auto parent{document.entities[i].parent_id};
    if (scene::IsValid(parent)) {
      source[i].parent_index = indices.Get(parent);
    }
  }

  for (const auto& entry : document.transforms) {
    source[indices.Get(entry.entity_id)].transform = entry.data;
  }

  Array<u32> remap{allocator};
  remap.Resize(source.GetSize());
  for (auto& index : remap) index = kSceneRootIndex;

  Array<u32> stack{allocator};
  cooked.Reserve(source.GetSize());
  for (u32 i{0}; i < source.GetSize(); ++i) {
    auto index{i};
    while (index != kSceneRootIndex && remap[index] == kSceneRootIndex) {
      stack.PushLast(index);
      index = source[index].parent_index;
    }

    while (!stack.IsEmpty()) {
      index = stack.TakeLast();
      auto entity{source[index]};
      if (entity.parent_index != kSceneRootIndex) {
        entity.parent_index = remap[entity.parent_index];
      }

      remap[index] = static_cast<u32>(cooked.GetSize());
      cooked.PushLast(entity);
    }
  }

  // Subsequent tables resolve IDs directly to their parent-first positions.
  for (u32 i{0}; i < cooked.GetSize(); ++i) {
    indices.Set(cooked[i].id, i);
  }
}

void CookTables(
    const scene::SceneDocument& document, memory::Allocator* allocator,
    const SceneIndices& indices, SceneResource& payload) {
  payload.static_models.Reserve(document.static_models.GetSize());

  for (const auto& entry : document.static_models) {
    payload.static_models.PushLast(
        SceneResourceStaticModel{
            indices.Get(entry.entity_id),
            GenerateResourceIdFromPath<StaticModelResource>(
                entry.data.asset_path)});
  }

  payload.meshes.Reserve(document.meshes.GetSize());

  for (const auto& entry : document.meshes) {
    payload.meshes.PushLast(
        SceneResourceMesh{
            indices.Get(entry.entity_id),
            GenerateResourceIdFromPath<StaticModelResource>(
                entry.data.asset_path),
            entry.data.mesh_id});
  }

  payload.skeletons.Reserve(document.skeletons.GetSize());

  for (const auto& entry : document.skeletons) {
    payload.skeletons.PushLast(
        SceneResourceSkeleton{
            indices.Get(entry.entity_id),
            GenerateResourceIdFromPath<SkeletonResource>(
                entry.data.asset_path)});
  }

  payload.skinned_meshes.Reserve(document.skinned_meshes.GetSize());

  for (const auto& entry : document.skinned_meshes) {
    payload.skinned_meshes.PushLast(
        SceneResourceSkinnedMesh{
            indices.Get(entry.entity_id),
            GenerateResourceIdFromPath<SkeletalModelResource>(
                entry.data.asset_path),
            entry.data.mesh_id, indices.Get(entry.data.skeleton_entity_id)});
  }

  payload.animations.Reserve(document.animations.GetSize());

  for (const auto& entry : document.animations) {
    auto qualified{TString::WithAllocator(allocator)};
    qualified.Append(entry.data.asset_path);
    qualified.Append(COMET_TCHAR("|"));
    qualified.Append(entry.data.clip);

    payload.animations.PushLast(
        SceneResourceAnimation{
            indices.Get(entry.entity_id),
            animation::GenerateAnimationClipId(CTStringView{qualified}),
            entry.data.speed, entry.data.loop_mode});
  }

  payload.lights.Reserve(document.lights.GetSize());

  for (const auto& entry : document.lights) {
    payload.lights.PushLast(
        SceneResourceLight{indices.Get(entry.entity_id), entry.data});
  }

  payload.cameras.Reserve(document.cameras.GetSize());

  for (const auto& entry : document.cameras) {
    payload.cameras.PushLast(
        SceneResourceCamera{indices.Get(entry.entity_id), entry.data});
  }

  VisitComponents(payload, [](auto& table) {
    OrderRows(table);
    return true;
  });
}
}  // namespace

bool CookSceneResource(
    const scene::SceneDocument& document, SceneResourceId id,
    memory::Allocator* allocator, SceneResource& resource) {
  if (!id ||
      document.entities.GetSize() > kMaxSceneEntityCount ||
      !scene::ValidateSceneDocument(document, allocator).IsValid()) {
    return false;
  }

  auto payload{MakeScene(allocator)};
  SceneIndices indices{allocator};

  CookHierarchy(document, allocator, indices, payload.entities);
  CookTables(document, allocator, indices, payload);

  if (!ValidateScene(payload, allocator)) return false;

  Publish(resource, payload, allocator, GetRaw(id));
  return true;
}

ResourceFile PackSceneResource(
    const SceneResource& resource, memory::Allocator* allocator) {
  if (!allocator || !resource.GetId() || !ValidateScene(resource, allocator)) {
    return {};
  }

  return internal::PackPrismValue(
      resource, static_cast<const SceneResourceData&>(resource), allocator);
}

bool TryUnpackSceneResource(
    const ResourceFile& file, memory::Allocator* scratch_allocator,
    memory::Allocator* payload_allocator, SceneResource& resource) {
  if (file.compression_mode != CompressionMode::None ||
      !scratch_allocator ||
      !payload_allocator) {
    return false;
  }

  // Component byte streams can exceed the row count limit. Their byte
  // lengths are checked against the remaining input and storage budget.
  auto limits{internal::RecordLimits(file, kMaxSceneEntityCount)};
  limits.byte_collection = file.data_size;
  SceneResource decoded{};

  if (!internal::TryReadPrismValue(
          file, scratch_allocator, scratch_allocator, decoded,
          static_cast<SceneResourceData&>(decoded), limits)) {
    return false;
  }

  if (!ValidateScene(decoded, scratch_allocator)) return false;

  Publish(resource, decoded, payload_allocator, decoded.id);
  return true;
}
}  // namespace resource
}  // namespace comet
