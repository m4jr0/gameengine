// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet/data/resource/scene/scene_resource.h"

#include <type_traits>

#include "comet/core/algorithm/sort.h"
#include "comet/core/container/map.h"
#include "comet/core/math/geometry.h"
#include "comet/core/math/math_scalar.h"
#include "comet/core/serialization/math_serialization.h"
#include "comet/data/scene/scene_validation.h"
#include "comet_data_pch.h"

namespace comet {
namespace resource {
const SceneResource::TypeId SceneResource::kResourceTypeId{
    COMET_STRING_ID(SceneResource::kResourceTypeName.data())};

namespace {
using namespace serialization;

// IDs are persistent wire values, independent of ECS registration order.
// A table has one fixed row schema per version. Empty tables are omitted.
template <typename Visit>
bool VisitTables(Visit visit) {
  return visit(
             1u, 1u, &SceneResource::static_models,
             &SceneResourceStaticModel::model_id) &&
         visit(
             2u, 1u, &SceneResource::meshes, &SceneResourceMesh::model_id,
             &SceneResourceMesh::mesh_id) &&
         visit(
             3u, 1u, &SceneResource::skeletons,
             &SceneResourceSkeleton::skeleton_id) &&
         visit(
             4u, 1u, &SceneResource::skinned_meshes,
             &SceneResourceSkinnedMesh::model_id,
             &SceneResourceSkinnedMesh::mesh_id,
             &SceneResourceSkinnedMesh::skeleton_index) &&
         visit(
             5u, 1u, &SceneResource::animations,
             &SceneResourceAnimation::clip_id, &SceneResourceAnimation::speed,
             &SceneResourceAnimation::loop_mode) &&
         visit(6u, 1u, &SceneResource::lights, &SceneResourceLight::data) &&
         visit(7u, 1u, &SceneResource::cameras, &SceneResourceCamera::data);
}

template <typename A, typename T>
bool Field(A& archive, T& value) {
  if constexpr (std::is_same_v<A, BinaryReader>) {
    return Deserialize(archive, value);
  } else {
    return Serialize(archive, value);
  }
}

template <typename A, typename Tag>
bool Field(A& archive, const ResourceIdT<Tag>& id) {
  return Serialize(archive, GetRaw(id));
}

template <typename Tag>
bool Field(BinaryReader& archive, ResourceIdT<Tag>& id) {
  RawResourceId raw{};
  if (!Deserialize(archive, raw)) return false;

  id = ResourceIdT<Tag>{raw};
  return true;
}

template <typename A, typename... Fields>
bool FieldsOf(A& archive, Fields&... fields) {
  return (Field(archive, fields) && ...);
}

template <typename A, typename T, typename... Members>
bool Row(A& archive, T& row, Members... members) {
  if constexpr (std::is_same_v<std::remove_const_t<T>, SceneResourceEntity>) {
    return FieldsOf(archive, row.id, row.parent_index, row.transform);
  } else {
    return FieldsOf(archive, row.entity_index, row.*members...);
  }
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

  if (resource.lights.IsEmpty() && resource.cameras.IsEmpty()) return true;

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

  const auto valid_pose = [&](u32 index, bool camera) {
    const auto& global{globals[index]};
    for (u32 column{0}; column < 4; ++column) {
      for (u32 row{0}; row < 4; ++row) {
        if (!math::IsFinite(global[column][row])) {
          return false;
        }
      }
    }

    const auto scale{math::ExtractScale(global)};
    if (!math::IsFinite(scale.z) || scale.z <= 0.000001f) return false;
    if (!camera) return true;

    if (!math::IsFinite(scale.x) ||
        !math::IsFinite(scale.y) ||
        scale.x <= 0.000001f ||
        scale.y <= 0.000001f) {
      return false;
    }

    // Cameras require a proper rotation basis (not a sheared or mirrored
    // transform). Scale itself is ignored when deriving the initial pose.
    const auto x{math::Vec3{global[0]} / scale.x};
    const auto y{math::Vec3{global[1]} / scale.y};
    const auto z{math::Vec3{global[2]} / scale.z};
    constexpr f32 tolerance{0.001f};
    return math::Abs(math::Dot(x, y)) <= tolerance &&
           math::Abs(math::Dot(x, z)) <= tolerance &&
           math::Abs(math::Dot(y, z)) <= tolerance &&
           math::Dot(math::Cross(x, y), z) >= 1.0f - tolerance;
  };
  for (const auto& entry : resource.lights)
    if (!valid_pose(entry.entity_index, false)) return false;
  for (const auto& entry : resource.cameras)
    if (!valid_pose(entry.entity_index, true)) return false;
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
        !scene::IsValidSceneTransform(entity.transform))
      return false;
    ids.Set(entity.id, true);
  }
  if (!VisitTables([&](u32, u32, auto member, auto...) {
        const auto& table{resource.*member};
        if (table.GetSize() > count) return false;
        for (usize i{0}; i < table.GetSize(); ++i) {
          if (table[i].entity_index >= count ||
              (i && table[i - 1].entity_index >= table[i].entity_index))
            return false;
        }
        return true;
      }))
    return false;

  // Geometry roles are mutually exclusive. Animation belongs to a skeleton,
  // and a mesh can reference any skeleton, including a later entity.
  Array<u8> occupied{allocator};
  occupied.Resize(count);
  const auto claim = [&](u32 index) {
    if (occupied[index]) return false;
    occupied[index] = 1;
    return true;
  };
  for (const auto& row : resource.static_models)
    if (!claim(row.entity_index) || !row.model_id) return false;
  for (const auto& row : resource.meshes)
    if (!claim(row.entity_index) ||
        !row.model_id ||
        !IsValidMeshSubassetId(row.mesh_id))
      return false;
  for (const auto& row : resource.skeletons)
    if (!claim(row.entity_index) || !row.skeleton_id) return false;
  for (const auto& row : resource.skinned_meshes)
    if (!claim(row.entity_index) ||
        !row.model_id ||
        !IsValidMeshSubassetId(row.mesh_id) ||
        !FindSceneComponent(resource.skeletons, row.skeleton_index))
      return false;
  for (const auto& row : resource.animations)
    if (!FindSceneComponent(resource.skeletons, row.entity_index) ||
        !row.clip_id ||
        !math::IsFinite(row.speed) ||
        row.speed < 0.0f ||
        row.loop_mode > 2)
      return false;

  return ValidateViews(resource, allocator);
}

template <typename T, typename... Members>
usize RowSize(Members... members) {
  SizeArchive size{};
  const T row{};
  return Row(size, row, members...) ? size.GetOffset() : 0;
}

template <typename T, typename... Members>
bool ReadRows(
    BinaryReader& reader, u32 count, Array<T>& table, Members... members) {
  const auto stride{RowSize<T>(members...)};
  if (!stride || count > reader.GetRemainingSize() / stride) return false;
  table.Resize(count);
  for (auto& row : table)
    if (!Row(reader, row, members...)) return false;
  return true;
}

template <typename A>
bool WriteTables(A& archive, const SceneResource& resource) {
  u32 count{0};
  VisitTables([&](u32, u32, auto member, auto...) {
    if (!(resource.*member).IsEmpty()) ++count;
    return true;
  });
  if (!Serialize(archive, count)) return false;
  return VisitTables([&]<typename T>(
                         u32 id, u32 version, Array<T> SceneResource::* member,
                         auto... members) {
    const auto& table{resource.*member};
    if (table.IsEmpty()) return true;
    const auto stride{RowSize<T>(members...)};
    if (!stride || table.GetSize() > kU32Max / stride) return false;
    const auto rows{static_cast<u32>(table.GetSize())};
    const auto bytes{static_cast<u32>(rows * stride)};
    if (!Serialize(archive, id) ||
        !Serialize(archive, version) ||
        !Serialize(archive, rows) ||
        !Serialize(archive, bytes))
      return false;
    for (const auto& row : table)
      if (!Row(archive, row, members...)) return false;
    return true;
  });
}

bool ReadTables(BinaryReader& reader, SceneResource& resource) {
  u32 count{};
  if (!Deserialize(reader, count)) return false;
  for (u32 i{0}; i < count; ++i) {
    u32 id{}, version{}, rows{}, bytes{};
    if (!FieldsOf(reader, id, version, rows, bytes) ||
        !rows ||
        rows > resource.entities.GetSize() ||
        bytes > reader.GetRemainingSize())
      return false;
    const u8* data{};
    if (!reader.ReadView(data, bytes)) return false;
    BinaryReader payload{data, bytes};
    // All tables are required when present. Reject unknown schemas instead
    // of silently dropping a component from the scene.
    bool found{false};
    if (!VisitTables([&]<typename T>(
                         u32 type, u32 expected_version,
                         Array<T> SceneResource::* member, auto... members) {
          if (type != id) return true;
          found = true;
          auto& table{resource.*member};
          return version == expected_version &&
                 table.IsEmpty() &&
                 ReadRows(payload, rows, table, members...) &&
                 payload.GetRemainingSize() == 0;
        }) ||
        !found)
      return false;
  }
  return true;
}

// Version 4 stored every geometry and playback field inline. Translate at
// the loading boundary so handlers only ever see typed, sparse tables.
bool ReadLegacyScene(BinaryReader& reader, u32 count, SceneResource& scene) {
  const auto stride{
      RowSize<SceneResourceEntity>() +
      5 * sizeof(RawResourceId) +
      3 * sizeof(u32) +
      sizeof(f32) +
      sizeof(u8)};
  if (count > reader.GetRemainingSize() / stride) return false;
  scene.entities.Resize(count);
  for (u32 i{0}; i < count; ++i) {
    StaticModelResourceId model{}, mesh_model{};
    SkeletonResourceId skeleton{};
    SkeletalModelResourceId skin_model{};
    u32 mesh{}, skin{}, owner{};
    animation::AnimationClipId clip{};
    f32 speed{};
    u8 loop{};
    if (!Row(reader, scene.entities[i]) ||
        !FieldsOf(
            reader, model, mesh_model, mesh, skeleton, skin_model, skin, owner,
            clip, speed, loop) ||
        (!mesh_model && mesh) ||
        (!skin_model && (skin || owner != kSceneRootIndex)) ||
        !math::IsFinite(speed) ||
        speed < 0.0f ||
        loop > 2)
      return false;
    if (model) scene.static_models.PushLast(SceneResourceStaticModel{i, model});
    if (mesh_model)
      scene.meshes.PushLast(SceneResourceMesh{i, mesh_model, mesh});
    if (skeleton) scene.skeletons.PushLast(SceneResourceSkeleton{i, skeleton});
    if (skin_model)
      scene.skinned_meshes.PushLast(
          SceneResourceSkinnedMesh{i, skin_model, skin, owner});
    if (clip)
      scene.animations.PushLast(SceneResourceAnimation{i, clip, speed, loop});
  }
  const auto views = [&]<typename T>(Array<T>& table) {
    u32 rows{};
    if (!Deserialize(reader, rows) ||
        rows > count ||
        !ReadRows(reader, rows, table, &T::data))
      return false;
    OrderRows(table);
    return true;
  };
  return views(scene.lights) && views(scene.cameras);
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

void Publish(
    SceneResource& target, SceneResource& source, memory::Allocator* allocator,
    RawResourceId id) {
  PublishRows(target.entities, source.entities, allocator);
  VisitTables([&](u32, u32, auto member, auto...) {
    PublishRows(target.*member, source.*member, allocator);
    return true;
  });
  target.id = id;
  target.type_id = SceneResource::kResourceTypeId;
}

SceneResource MakeScene(memory::Allocator* allocator) {
  SceneResource scene{};
  scene.entities = Array<SceneResourceEntity>{allocator};
  VisitTables(
      [&]<typename T>(u32, u32, Array<T> SceneResource::* member, auto...) {
        scene.*member = Array<T>{allocator};
        return true;
      });
  return scene;
}

using SceneIndices = Map<scene::SceneEntityId, u32>;

void CookHierarchy(
    const scene::SceneDocument& document, memory::Allocator* allocator,
    SceneIndices& indices, Array<SceneResourceEntity>& cooked) {
  if (!document.entities.IsEmpty())
    indices.Reserve(document.entities.GetSize());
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
      if (entity.parent_index != kSceneRootIndex)
        entity.parent_index = remap[entity.parent_index];
      remap[index] = static_cast<u32>(cooked.GetSize());
      cooked.PushLast(entity);
    }
  }
  // Subsequent tables resolve IDs directly to their parent-first positions.
  for (u32 i{0}; i < cooked.GetSize(); ++i) indices.Set(cooked[i].id, i);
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
  for (const auto& entry : document.lights)
    payload.lights.PushLast(
        SceneResourceLight{indices.Get(entry.entity_id), entry.data});
  payload.cameras.Reserve(document.cameras.GetSize());
  for (const auto& entry : document.cameras)
    payload.cameras.PushLast(
        SceneResourceCamera{indices.Get(entry.entity_id), entry.data});
  VisitTables([&](u32, u32, auto member, auto...) {
    OrderRows(payload.*member);
    return true;
  });
}

}  // namespace

bool CookSceneResource(
    const scene::SceneDocument& document, SceneResourceId id,
    memory::Allocator* allocator, SceneResource& resource) {
  if (!id ||
      document.entities.GetSize() > kMaxSceneEntityCount ||
      !scene::ValidateSceneDocument(document, allocator).IsValid())
    return false;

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
  ResourceFile file{};
  if (!resource.GetId() ||
      resource.type_id != SceneResource::kResourceTypeId ||
      !ValidateScene(resource, allocator))
    return file;
  const auto count{static_cast<u32>(resource.entities.GetSize())};
  const auto write = [&](auto& archive) {
    if (!Serialize(archive, kSceneResourceVersion) ||
        !Serialize(archive, resource.id) ||
        !Serialize(archive, count))
      return false;
    for (const auto& entity : resource.entities)
      if (!Row(archive, entity)) return false;
    return WriteTables(archive, resource);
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

bool TryUnpackSceneResource(
    const ResourceFile& file, memory::Allocator* scratch_allocator,
    memory::Allocator* payload_allocator, SceneResource& resource) {
  if (!scratch_allocator ||
      !payload_allocator ||
      !ValidateResourceFile(file) ||
      file.resource_type_id != SceneResource::kResourceTypeId ||
      file.compression_mode != CompressionMode::None ||
      file.descr_size)
    return false;
  BinaryReader reader{file.data.GetData(), file.data.GetSize()};
  u32 version{}, count{};
  RawResourceId id{kInvalidRawResourceId};
  if (!Deserialize(reader, version) ||
      (version != kSceneResourceVersion && version != 4) ||
      !Deserialize(reader, id) ||
      id == kInvalidRawResourceId ||
      (file.resource_id != kInvalidRawResourceId && file.resource_id != id) ||
      !Deserialize(reader, count) ||
      count > kMaxSceneEntityCount)
    return false;
  auto decoded{MakeScene(scratch_allocator)};
  if (version == 4) {
    if (!ReadLegacyScene(reader, count, decoded)) return false;
  } else if (
      !ReadRows(reader, count, decoded.entities) ||
      !ReadTables(reader, decoded)) {
    return false;
  }
  if (reader.GetRemainingSize() || !ValidateScene(decoded, scratch_allocator))
    return false;
  Publish(resource, decoded, payload_allocator, id);
  return true;
}
}  // namespace resource
}  // namespace comet
