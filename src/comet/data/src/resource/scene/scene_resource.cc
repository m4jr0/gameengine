// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/scene/scene_resource.h"
////////////////////////////////////////////////////////////////////////////////

#include "../../scene/scene_validation_internal.h"
#include "comet/core/algorithm/sort.h"
#include "comet/data/resource/prism/prism_resource.h"
#include "comet/data/scene/scene_validation.h"
#include "scene_resource_internal.h"

namespace comet {
namespace resource {
const SceneResource::TypeId SceneResource::kResourceTypeId{
    COMET_STRING_ID(kResourceTypeName.data())};

namespace {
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

using SceneIndices = scene::internal::EntityIndices;

void CookHierarchy(
    const scene::SceneDocument& document, const Array<u32>& parent_first,
    SceneIndices& indices, Array<SceneResourceEntity>& cooked) {
  cooked.Reserve(parent_first.GetSize());

  for (const auto index : parent_first) {
    const auto& source{document.entities[index]};
    auto& entity{cooked.EmplaceLast()};
    entity.id = source.id;

    if (scene::IsValid(source.parent_id)) {
      entity.parent_index = indices.Get(source.parent_id);
    }

    indices.Set(entity.id, static_cast<u32>(cooked.GetSize() - 1));
  }

  for (const auto& entry : document.transforms) {
    cooked[indices.Get(entry.entity_id)].transform = entry.data;
  }
}

void CookTables(
    const scene::SceneDocument& document, memory::Allocator* allocator,
    const SceneIndices& indices, SceneResource& payload) {
  payload.static_models.Reserve(document.static_models.GetSize());

  for (const auto& entry : document.static_models) {
    payload.static_models.PushLast(
        SceneResourceStaticModel{
            .entity_index = indices.Get(entry.entity_id),
            .model_id = GenerateResourceIdFromPath<StaticModelResource>(
                entry.data.asset_path),
        });
  }

  payload.meshes.Reserve(document.meshes.GetSize());

  for (const auto& entry : document.meshes) {
    payload.meshes.PushLast(
        SceneResourceMesh{
            .entity_index = indices.Get(entry.entity_id),
            .model_id = GenerateResourceIdFromPath<StaticModelResource>(
                entry.data.asset_path),
            .mesh_id = entry.data.mesh_id,
        });
  }

  payload.skeletons.Reserve(document.skeletons.GetSize());

  for (const auto& entry : document.skeletons) {
    payload.skeletons.PushLast(
        SceneResourceSkeleton{
            .entity_index = indices.Get(entry.entity_id),
            .skeleton_id = GenerateResourceIdFromPath<SkeletonResource>(
                entry.data.asset_path),
        });
  }

  payload.skinned_meshes.Reserve(document.skinned_meshes.GetSize());

  for (const auto& entry : document.skinned_meshes) {
    payload.skinned_meshes.PushLast(
        SceneResourceSkinnedMesh{
            .entity_index = indices.Get(entry.entity_id),
            .model_id = GenerateResourceIdFromPath<SkeletalModelResource>(
                entry.data.asset_path),
            .mesh_id = entry.data.mesh_id,
            .skeleton_index = indices.Get(entry.data.skeleton_entity_id),
        });
  }

  payload.animations.Reserve(document.animations.GetSize());

  for (const auto& entry : document.animations) {
    payload.animations.PushLast(
        SceneResourceAnimation{
            .entity_index = indices.Get(entry.entity_id),
            .clip_id = animation::GenerateQualifiedAnimationClipId(
                entry.data.asset_path, entry.data.clip, allocator),
            .speed = entry.data.speed,
            .loop_mode = entry.data.loop_mode,
        });
  }

  payload.lights.Reserve(document.lights.GetSize());

  for (const auto& entry : document.lights) {
    payload.lights.PushLast(
        SceneResourceLight{
            .entity_index = indices.Get(entry.entity_id),
            .data = entry.data,
        });
  }

  payload.cameras.Reserve(document.cameras.GetSize());

  for (const auto& entry : document.cameras) {
    payload.cameras.PushLast(
        SceneResourceCamera{
            .entity_index = indices.Get(entry.entity_id),
            .data = entry.data,
        });
  }

  internal::VisitSceneComponentTables(payload, [](auto& table) {
    Sort(table, [](const auto& a, const auto& b) {
      return a.entity_index < b.entity_index;
    });

    return true;
  });
}
}  // namespace

bool CookSceneResource(
    const scene::SceneDocument& document, SceneResourceId id,
    memory::Allocator* allocator, SceneResource& resource,
    scene::SceneValidationResult* validation,
    prism::ValidationDiagnostic* diagnostic) {
  if (diagnostic) diagnostic->Clear();
  if (validation) *validation = {};
  if (!id || !allocator) return false;

  auto payload{MakeScene(allocator)};
  {
    SceneIndices indices{allocator};
    Array<u32> parent_first{allocator};
    const auto result{scene::internal::ValidateAndIndex(
        document, indices, &parent_first, diagnostic)};
    if (validation) *validation = result;
    if (!result.IsValid()) return false;

    CookHierarchy(document, parent_first, indices, payload.entities);
    CookTables(document, allocator, indices, payload);
  }

  // ValidateAndIndex already checked the copied properties and unique IDs.
  // Cooking introduces new parent indices, resource links and world poses.
  if (!internal::ValidateCookedLayout(payload, allocator)) return false;

  Publish(resource, payload, allocator, GetRaw(id));
  return true;
}

ResourceFile PackSceneResource(
    const SceneResource& resource, memory::Allocator* allocator) {
  if (!allocator ||
      !resource.GetId() ||
      !ValidateSceneResource(resource, allocator)) {
    return {};
  }

  return PackPrismValue(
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
  auto limits{GetPrismRecordLimits(file, kMaxSceneEntityCount)};
  limits.byte_collection = file.data_size;
  SceneResource decoded{};

  if (!internal::TryReadPrismValue(
          file, scratch_allocator, scratch_allocator, decoded,
          static_cast<SceneResourceData&>(decoded), limits)) {
    return false;
  }

  if (!ValidateSceneResource(decoded, scratch_allocator)) return false;

  Publish(resource, decoded, payload_allocator, decoded.id);
  return true;
}
}  // namespace resource
}  // namespace comet
