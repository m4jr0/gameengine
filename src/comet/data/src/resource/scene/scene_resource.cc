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

SceneResource GenerateScene(memory::Allocator* allocator) {
  SceneResource scene{};
  reflection::ForEachProperty<SceneResourceData>([&](const auto& property) {
    auto& table{scene.*property.member};
    table = remove_cvref_t<decltype(table)>{allocator};
  });

  return scene;
}

using scene::internal::SceneEntityIndexMap;

void CookHierarchy(
    const scene::SceneDocument& document, const Array<u32>& parent_first_order,
    SceneEntityIndexMap& entity_indices, Array<SceneResourceEntity>& cooked) {
  cooked.Reserve(parent_first_order.GetSize());

  // Authored rows may list children before parents.
  // Walk the document in parent-first order and replace each ID's document
  // index with its cooked index.
  // Every parent lookup below therefore already returns a cooked index.
  for (u32 cooked_index{0}; cooked_index < parent_first_order.GetSize();
       ++cooked_index) {
    const auto document_index{parent_first_order[cooked_index]};
    const auto& source{document.entities[document_index]};
    auto& entity{cooked.EmplaceLast()};
    entity.id = source.id;

    if (scene::IsValid(source.parent_id)) {
      entity.parent_index = entity_indices.Get(source.parent_id);
    }

    entity_indices.Set(entity.id, cooked_index);
  }

  for (const auto& entry : document.transforms) {
    cooked[entity_indices.Get(entry.entity_id)].transform = entry.data;
  }
}

void CookStaticGeometry(
    const scene::SceneDocument& document,
    const SceneEntityIndexMap& entity_indices, SceneResource& payload) {
  payload.static_models.Reserve(document.static_models.GetSize());

  for (const auto& entry : document.static_models) {
    payload.static_models.PushLast(
        SceneResourceStaticModel{
            .entity_index = entity_indices.Get(entry.entity_id),
            .model_id = GenerateResourceIdFromPath<StaticModelResource>(
                entry.data.asset_path.path),
        });
  }

  payload.meshes.Reserve(document.meshes.GetSize());

  for (const auto& entry : document.meshes) {
    payload.meshes.PushLast(
        SceneResourceMesh{
            .entity_index = entity_indices.Get(entry.entity_id),
            .model_id = GenerateResourceIdFromPath<StaticModelResource>(
                entry.data.asset_path.path),
            .mesh_id = entry.data.mesh_id,
        });
  }
}

void CookRigComponents(
    const scene::SceneDocument& document, memory::Allocator* allocator,
    const SceneEntityIndexMap& entity_indices, SceneResource& payload) {
  payload.skeletons.Reserve(document.skeletons.GetSize());

  for (const auto& entry : document.skeletons) {
    payload.skeletons.PushLast(
        SceneResourceSkeleton{
            .entity_index = entity_indices.Get(entry.entity_id),
            .skeleton_id = GenerateResourceIdFromPath<SkeletonResource>(
                entry.data.asset_path.path),
        });
  }

  payload.skinned_meshes.Reserve(document.skinned_meshes.GetSize());

  for (const auto& entry : document.skinned_meshes) {
    payload.skinned_meshes.PushLast(
        SceneResourceSkinnedMesh{
            .entity_index = entity_indices.Get(entry.entity_id),
            .model_id = GenerateResourceIdFromPath<SkeletalModelResource>(
                entry.data.asset_path.path),
            .mesh_id = entry.data.mesh_id,
            .skeleton_index = entity_indices.Get(entry.data.skeleton_entity_id),
        });
  }

  payload.animations.Reserve(document.animations.GetSize());

  for (const auto& entry : document.animations) {
    payload.animations.PushLast(
        SceneResourceAnimation{
            .entity_index = entity_indices.Get(entry.entity_id),
            .clip_id = animation::GenerateQualifiedAnimationClipId(
                entry.data.asset_path.path, entry.data.clip, allocator),
            .speed = entry.data.speed,
            .loop_mode = entry.data.loop_mode,
        });
  }
}

void CookViews(
    const scene::SceneDocument& document,
    const SceneEntityIndexMap& entity_indices, SceneResource& payload) {
  payload.lights.Reserve(document.lights.GetSize());

  for (const auto& entry : document.lights) {
    payload.lights.PushLast(
        SceneResourceLight{
            .entity_index = entity_indices.Get(entry.entity_id),
            .data = entry.data,
        });
  }

  payload.cameras.Reserve(document.cameras.GetSize());

  for (const auto& entry : document.cameras) {
    payload.cameras.PushLast(
        SceneResourceCamera{
            .entity_index = entity_indices.Get(entry.entity_id),
            .data = entry.data,
        });
  }
}

void CookTables(
    const scene::SceneDocument& document, memory::Allocator* allocator,
    const SceneEntityIndexMap& entity_indices, SceneResource& payload) {
  CookStaticGeometry(document, entity_indices, payload);
  CookRigComponents(document, allocator, entity_indices, payload);
  CookViews(document, entity_indices, payload);

  // Remapping the owners can change row order. Lookups use binary search.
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
  if (validation) *validation = scene::SceneValidationResult::Ok();
  if (!id || !allocator) return false;

  auto payload{GenerateScene(allocator)};
  {
    SceneEntityIndexMap entity_indices{allocator};
    Array<u32> parent_first_order{allocator};
    const auto result{scene::internal::ValidateAndIndex(
        document, entity_indices, &parent_first_order, diagnostic)};
    if (result.HasError()) {
      if (validation) *validation = result;
      return false;
    }

    CookHierarchy(
        document, parent_first_order, entity_indices, payload.entities);
    CookTables(document, allocator, entity_indices, payload);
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

  return internal::PackValidatedPrismValue(
      resource, static_cast<const SceneResourceData&>(resource),
      CompressionMode::None, allocator);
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
