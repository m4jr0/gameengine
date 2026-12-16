// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet_data_pch.h"

#include "comet/data/resource/scene/scene_resource.h"

#include "comet/core/container/map.h"
#include "comet/core/serialization/math_serialization.h"
#include "comet/data/scene/scene_validation.h"

namespace comet {
namespace resource {
const SceneResource::TypeId SceneResource::kResourceTypeId{
    COMET_STRING_ID(SceneResource::kResourceTypeName.data())};

namespace {
using namespace serialization;

template <typename A>
bool WriteEntity(A& archive, const SceneResourceEntity& entity) {
  return Serialize(archive, entity.id) &&
         Serialize(archive, entity.parent_index) &&
         Serialize(archive, entity.transform) &&
         Serialize(archive, GetRaw(entity.static_model_id)) &&
         Serialize(archive, GetRaw(entity.mesh_model_id)) &&
         Serialize(archive, entity.mesh_id);
}

bool ReadEntity(BinaryReader& archive, SceneResourceEntity& entity) {
  RawResourceId model_id{}, mesh_model_id{};
  if (!Deserialize(archive, entity.id) ||
      !Deserialize(archive, entity.parent_index) ||
      !Deserialize(archive, entity.transform) ||
      !Deserialize(archive, model_id) ||
      !Deserialize(archive, mesh_model_id) ||
      !Deserialize(archive, entity.mesh_id)) return false;
  entity.static_model_id = StaticModelResourceId{model_id};
  entity.mesh_model_id = StaticModelResourceId{mesh_model_id};
  return true;
}

bool ValidateEntities(const Array<SceneResourceEntity>& entities,
                      memory::Allocator* allocator) {
  if (entities.GetSize() > kMaxSceneEntityCount) return false;
  Map<scene::SceneEntityId, bool> ids{allocator};
  if (!entities.IsEmpty()) ids.Reserve(entities.GetSize());
  for (usize i{0}; i < entities.GetSize(); ++i) {
    const auto& entity{entities[i]};
    if ((entity.parent_index != kSceneRootIndex && entity.parent_index >= i) ||
        !scene::IsValid(entity.id) || ids.TryGet(entity.id) != nullptr ||
        !scene::IsValidSceneTransform(entity.transform) ||
        (entity.static_model_id && entity.mesh_model_id) ||
        (entity.mesh_model_id.IsValid() != (entity.mesh_id != 0)) ||
        entity.mesh_id == kU32Max) {
      return false;
    }
    ids.Set(entity.id, true);
  }
  return true;
}
}  // namespace

bool CookSceneResource(const scene::SceneDocument& document, SceneResourceId id,
                       memory::Allocator* allocator, SceneResource& resource) {
  if (!id || document.entities.GetSize() > kMaxSceneEntityCount ||
      !scene::ValidateSceneDocument(document, allocator).IsValid()) return false;

  Map<scene::SceneEntityId, u32> indices{allocator};
  if (!document.entities.IsEmpty()) indices.Reserve(document.entities.GetSize());
  Array<SceneResourceEntity> source{allocator};
  source.Resize(document.entities.GetSize());
  for (u32 i{0}; i < source.GetSize(); ++i) {
    source[i].id = document.entities[i].id;
    indices.Set(source[i].id, i);
  }
  for (u32 i{0}; i < source.GetSize(); ++i) {
    const auto parent{document.entities[i].parent_id};
    if (scene::IsValid(parent)) source[i].parent_index = indices.Get(parent);
  }
  for (const auto& entry : document.transforms)
    source[indices.Get(entry.entity_id)].transform = entry.data;
  for (const auto& entry : document.static_models) {
    auto model_id{GenerateResourceIdFromPath<StaticModelResource>(
        entry.data.asset_path)};
    if (!model_id) return false;
    source[indices.Get(entry.entity_id)].static_model_id = model_id;
  }
  for (const auto& entry : document.meshes) {
    const auto model_id{GenerateResourceIdFromPath<StaticModelResource>(
        entry.data.asset_path)};
    if (!model_id) return false;
    auto& entity{source[indices.Get(entry.entity_id)]};
    entity.mesh_model_id = model_id;
    entity.mesh_id = entry.data.mesh_id;
  }

  Array<u32> remap{allocator};
  remap.Resize(source.GetSize());
  for (auto& index : remap) index = kSceneRootIndex;
  Array<u32> stack{allocator};
  Array<SceneResourceEntity> cooked{allocator};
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
      if (entity.parent_index != kSceneRootIndex)
        entity.parent_index = remap[entity.parent_index];
      remap[index] = static_cast<u32>(cooked.GetSize());
      cooked.PushLast(entity);
    }
  }
  resource.entities = std::move(cooked);
  resource.id = GetRaw(id);
  resource.type_id = SceneResource::kResourceTypeId;
  return true;
}

ResourceFile PackSceneResource(const SceneResource& resource,
                               memory::Allocator* allocator) {
  ResourceFile file{};
  if (!resource.GetId() || resource.type_id != SceneResource::kResourceTypeId ||
      !ValidateEntities(resource.entities, allocator)) return file;
  const auto count{static_cast<u32>(resource.entities.GetSize())};
  const auto write = [&](auto& archive) {
    if (!Serialize(archive, kSceneResourceVersion) ||
        !Serialize(archive, resource.id) || !Serialize(archive, count)) return false;
    for (const auto& entity : resource.entities)
      if (!WriteEntity(archive, entity)) return false;
    return true;
  };
  SizeArchive size{};
  if (!write(size)) return file;
  file.data = Array<u8>{allocator};
  file.descr = Array<u8>{allocator};
  file.data.Resize(size.GetOffset());
  BinaryWriter writer{file.data.GetData(), file.data.GetSize()};
  if (!write(writer)) return {};
  file.resource_id = resource.id;
  file.resource_type_id = SceneResource::kResourceTypeId;
  file.data_size = file.packed_data_size = file.data.GetSize();
  return file;
}

bool UnpackSceneResource(const ResourceFile& file,
                         memory::Allocator* scratch_allocator,
                         memory::Allocator* payload_allocator,
                         SceneResource& resource) {
  if (file.resource_type_id != SceneResource::kResourceTypeId ||
      file.compression_mode != CompressionMode::None ||
      file.descr_size != 0 || file.packed_descr_size != 0 ||
      !file.descr.IsEmpty() || file.data_size != file.data.GetSize() ||
      file.packed_data_size != file.data_size) return false;
  BinaryReader reader{file.data.GetData(), file.data.GetSize()};
  u32 version{}, count{};
  RawResourceId id{kInvalidRawResourceId};
  if (!Deserialize(reader, version) || version != kSceneResourceVersion ||
      !Deserialize(reader, id) || id == kInvalidRawResourceId ||
      (file.resource_id != kInvalidRawResourceId && file.resource_id != id) ||
      !Deserialize(reader, count) || count > kMaxSceneEntityCount)
    return false;
  // 128-bit ID, parent index, ten floats, two raw model IDs and mesh ID.
  constexpr usize kEntitySize{2 * sizeof(u64) + sizeof(u32) +
                              10 * sizeof(f32) + 2 * sizeof(RawResourceId) +
                              sizeof(u32)};
  if (reader.GetRemainingSize() != count * kEntitySize) return false;
  Array<SceneResourceEntity> entities{scratch_allocator};
  entities.Resize(count);
  for (auto& entity : entities)
    if (!ReadEntity(reader, entity)) return false;
  if (!ValidateEntities(entities, scratch_allocator)) return false;
  if (scratch_allocator == payload_allocator) {
    resource.entities = std::move(entities);
  } else {
    Array<SceneResourceEntity> payload{payload_allocator};
    payload.PushFromRange(entities);
    resource.entities = std::move(payload);
  }
  resource.id = id;
  resource.type_id = file.resource_type_id;
  return true;
}
}  // namespace resource
}  // namespace comet
