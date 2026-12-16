// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet_data_pch.h"

#include <cmath>

#include "comet/data/resource/scene/scene_resource.h"

#include "comet/core/container/map.h"
#include "comet/core/math/geometry.h"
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
         Serialize(archive, entity.mesh_id) &&
         Serialize(archive, GetRaw(entity.skeleton_id)) &&
         Serialize(archive, GetRaw(entity.skinned_model_id)) &&
         Serialize(archive, entity.skinned_mesh_id) &&
         Serialize(archive, entity.skeleton_index) &&
         Serialize(archive, GetRaw(entity.animation_id)) &&
         Serialize(archive, entity.animation_speed) &&
         Serialize(archive, entity.animation_loop_mode);
}

bool ReadEntity(BinaryReader& archive, SceneResourceEntity& entity) {
  RawResourceId model_id{}, mesh_model_id{}, skeleton_id{}, skinned_id{}, clip_id{};
  if (!Deserialize(archive, entity.id) ||
      !Deserialize(archive, entity.parent_index) ||
      !Deserialize(archive, entity.transform) ||
      !Deserialize(archive, model_id) ||
      !Deserialize(archive, mesh_model_id) ||
      !Deserialize(archive, entity.mesh_id) ||
      !Deserialize(archive, skeleton_id) ||
      !Deserialize(archive, skinned_id) ||
      !Deserialize(archive, entity.skinned_mesh_id) ||
      !Deserialize(archive, entity.skeleton_index) ||
      !Deserialize(archive, clip_id) ||
      !Deserialize(archive, entity.animation_speed) ||
      !Deserialize(archive, entity.animation_loop_mode)) return false;
  entity.skeleton_id = SkeletonResourceId{skeleton_id};
  entity.skinned_model_id = SkeletalModelResourceId{skinned_id};
  entity.animation_id = animation::AnimationClipId{clip_id};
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
        entity.mesh_id == kU32Max ||
        ((entity.static_model_id || entity.mesh_model_id) &&
         (entity.skeleton_id || entity.skinned_model_id)) ||
        (entity.skeleton_id && entity.skinned_model_id) ||
        (entity.skinned_model_id.IsValid() != (entity.skinned_mesh_id != 0)) ||
        entity.skinned_mesh_id == kU32Max ||
        (entity.skinned_model_id.IsValid() != (entity.skeleton_index != kSceneRootIndex)) ||
        (entity.skinned_model_id && (entity.skeleton_index >= entities.GetSize() ||
                                    !entities[entity.skeleton_index].skeleton_id)) ||
        (entity.animation_id && !entity.skeleton_id) ||
        !std::isfinite(entity.animation_speed) || entity.animation_speed < 0.0f || entity.animation_loop_mode > 2) {
      return false;
    }
    ids.Set(entity.id, true);
  }
  return true;
}
template <typename T, typename Validate>
bool ValidateTable(const Array<T>& table, usize count, memory::Allocator* allocator,
                   Validate validate) {
  if (table.GetSize() > count) return false;
  // A sparse table can only have one entry per entity.
  Map<u32, bool> seen{allocator};
  for (const auto& entry : table) {
    if (entry.entity_index >= count || seen.TryGet(entry.entity_index) ||
        !validate(entry.data)) return false;
    seen.Set(entry.entity_index, true);
  }
  return true;
}

bool ValidateViews(const SceneResource& resource, memory::Allocator* allocator) {
  bool has_main{false};
  if (!ValidateTable(resource.lights, resource.entities.GetSize(), allocator,
      scene::IsValidSceneLight) ||
      !ValidateTable(resource.cameras, resource.entities.GetSize(), allocator,
      [&](const scene::SceneCamera& data) {
        if (!scene::IsValidSceneCamera(data) || (data.is_main && has_main))
          return false;
        has_main |= data.is_main;
        return true;
      })) return false;

  if (resource.lights.IsEmpty() && resource.cameras.IsEmpty()) return true;
  Array<math::Mat4> globals{allocator};
  globals.Reserve(resource.entities.GetSize());
  for (const auto& entry : resource.entities) {
    const auto local{math::ComposeTransform(entry.transform.position,
        entry.transform.rotation, entry.transform.scale)};
    globals.PushLast(entry.parent_index == kSceneRootIndex ? local :
                     globals[entry.parent_index] * local);
  }
  const auto valid_pose = [&](u32 index, bool camera) {
    const auto& global{globals[index]};
    for (u32 column{0}; column < 4; ++column)
      for (u32 row{0}; row < 4; ++row)
        if (!std::isfinite(global[column][row])) return false;
    const auto scale{math::ExtractScale(global)};
    if (!std::isfinite(scale.z) || scale.z <= 0.000001f) return false;
    if (!camera) return true;
    if (!std::isfinite(scale.x) || !std::isfinite(scale.y) ||
        scale.x <= 0.000001f || scale.y <= 0.000001f) return false;
    // Cameras require a proper rotation basis (not a sheared or mirrored
    // transform). Scale itself is ignored when deriving the initial pose.
    const auto x{math::Vec3{global[0]} / scale.x};
    const auto y{math::Vec3{global[1]} / scale.y};
    const auto z{math::Vec3{global[2]} / scale.z};
    constexpr f32 tolerance{0.001f};
    return std::abs(math::Dot(x, y)) <= tolerance &&
        std::abs(math::Dot(x, z)) <= tolerance &&
        std::abs(math::Dot(y, z)) <= tolerance &&
        math::Dot(math::Cross(x, y), z) >= 1.0f - tolerance;
  };
  for (const auto& entry : resource.lights)
    if (!valid_pose(entry.entity_index, false)) return false;
  for (const auto& entry : resource.cameras)
    if (!valid_pose(entry.entity_index, true)) return false;
  return true;
}

template <typename A, typename T>
bool WriteTable(A& archive, const Array<T>& table) {
  if (!Serialize(archive, static_cast<u32>(table.GetSize()))) return false;
  for (const auto& entry : table)
    if (!Serialize(archive, entry.entity_index) ||
        !Serialize(archive, entry.data)) return false;
  return true;
}

template <typename T>
bool ReadTable(BinaryReader& reader, u32 entity_count, usize entry_size,
               Array<T>& table) {
  u32 count{};
  if (!Deserialize(reader, count) || count > entity_count ||
      count > reader.GetRemainingSize() / entry_size) return false;
  table.Resize(count);
  for (auto& entry : table)
    if (!Deserialize(reader, entry.entity_index) ||
        !Deserialize(reader, entry.data)) return false;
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

  for (const auto& entry : document.skeletons) {
    auto& entity{source[indices.Get(entry.entity_id)]};
    entity.skeleton_id = GenerateResourceIdFromPath<SkeletonResource>(
        entry.data.asset_path);
    if (!entity.skeleton_id) return false;
  }
  for (const auto& entry : document.skinned_meshes) {
    auto& entity{source[indices.Get(entry.entity_id)]};
    entity.skinned_model_id = GenerateResourceIdFromPath<SkeletalModelResource>(
        entry.data.asset_path);
    if (!entity.skinned_model_id) return false;
    entity.skinned_mesh_id = entry.data.mesh_id;
    entity.skeleton_index = indices.Get(entry.data.skeleton_entity_id);
  }
  for (const auto& entry : document.animations) {
    auto& entity{source[indices.Get(entry.entity_id)]};
    auto qualified{TString::WithAllocator(allocator)};
    qualified.Append(entry.data.asset_path);
    qualified.Append(COMET_TCHAR("|"));
    qualified.Append(entry.data.clip);
    entity.animation_id = animation::GenerateAnimationClipId(CTStringView{qualified});
    entity.animation_speed = entry.data.speed;
    entity.animation_loop_mode = entry.data.loop_mode;
    if (!entity.animation_id) return false;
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
  for (auto& entity : cooked)
    if (entity.skeleton_index != kSceneRootIndex)
      entity.skeleton_index = remap[entity.skeleton_index];
  if (!ValidateEntities(cooked, allocator)) return false;
  SceneResource payload{};
  payload.lights = Array<SceneResourceLight>{allocator};
  payload.cameras = Array<SceneResourceCamera>{allocator};
  for (const auto& entry : document.lights)
    payload.lights.PushLast(SceneResourceLight{remap[indices.Get(entry.entity_id)], entry.data});
  for (const auto& entry : document.cameras)
    payload.cameras.PushLast(SceneResourceCamera{remap[indices.Get(entry.entity_id)], entry.data});
  payload.entities = std::move(cooked);
  if (!ValidateViews(payload, allocator)) return false;
  resource.entities = std::move(payload.entities);
  resource.lights = std::move(payload.lights);
  resource.cameras = std::move(payload.cameras);
  resource.id = GetRaw(id);
  resource.type_id = SceneResource::kResourceTypeId;
  return true;
}

ResourceFile PackSceneResource(const SceneResource& resource,
                               memory::Allocator* allocator) {
  ResourceFile file{};
  if (!resource.GetId() || resource.type_id != SceneResource::kResourceTypeId ||
      !ValidateEntities(resource.entities, allocator) ||
      !ValidateViews(resource, allocator)) return file;
  const auto count{static_cast<u32>(resource.entities.GetSize())};
  const auto write = [&](auto& archive) {
    if (!Serialize(archive, kSceneResourceVersion) ||
        !Serialize(archive, resource.id) || !Serialize(archive, count)) return false;
    for (const auto& entity : resource.entities)
      if (!WriteEntity(archive, entity)) return false;
    return WriteTable(archive, resource.lights) &&
           WriteTable(archive, resource.cameras);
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
  // 128-bit entity ID, parent index, TRS, typed resource IDs, mesh IDs,
  // skeleton index and animation speed.
  constexpr usize kEntitySize{2 * sizeof(u64) + sizeof(u32) +
                              11 * sizeof(f32) + 5 * sizeof(RawResourceId) +
                              3 * sizeof(u32) + sizeof(u8)};
  if (reader.GetRemainingSize() < count * kEntitySize + 2 * sizeof(u32)) return false;
  Array<SceneResourceEntity> entities{scratch_allocator};
  entities.Resize(count);
  for (auto& entity : entities)
    if (!ReadEntity(reader, entity)) return false;
  if (!ValidateEntities(entities, scratch_allocator)) return false;
  SceneResource decoded{};
  decoded.entities = std::move(entities);
  decoded.lights = Array<SceneResourceLight>{scratch_allocator};
  decoded.cameras = Array<SceneResourceCamera>{scratch_allocator};
  constexpr usize kLightSize{2 * sizeof(u32) + 11 * sizeof(f32) + 2 * sizeof(u8)};
  constexpr usize kCameraSize{sizeof(u32) + 3 * sizeof(f32) + sizeof(u8)};
  if (!ReadTable(reader, count, kLightSize, decoded.lights) ||
      !ReadTable(reader, count, kCameraSize, decoded.cameras) ||
      reader.GetRemainingSize() != 0 || !ValidateViews(decoded, scratch_allocator))
    return false;
  if (scratch_allocator == payload_allocator) {
    resource.entities = std::move(decoded.entities);
    resource.lights = std::move(decoded.lights);
    resource.cameras = std::move(decoded.cameras);
  } else {
    Array<SceneResourceEntity> payload{payload_allocator};
    payload.PushFromRange(decoded.entities);
    resource.lights = Array<SceneResourceLight>{payload_allocator};
    resource.lights.PushFromRange(decoded.lights);
    resource.cameras = Array<SceneResourceCamera>{payload_allocator};
    resource.cameras.PushFromRange(decoded.cameras);
    resource.entities = std::move(payload);
  }
  resource.id = id;
  resource.type_id = file.resource_type_id;
  return true;
}
}  // namespace resource
}  // namespace comet
