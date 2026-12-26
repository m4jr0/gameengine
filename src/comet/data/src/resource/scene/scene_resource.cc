// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/scene/scene_resource.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/algorithm/sort.h"
#include "comet/core/container/map.h"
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

  if (!ValidateSceneResource(payload, allocator)) return false;

  Publish(resource, payload, allocator, GetRaw(id));
  return true;
}

ResourceFile PackSceneResource(
    const SceneResource& resource, memory::Allocator* allocator) {
  if (!allocator || !resource.GetId() ||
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
