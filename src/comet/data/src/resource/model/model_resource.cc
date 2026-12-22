// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet/core/memory/memory_utils.h"
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/model/model_resource.h"
////////////////////////////////////////////////////////////////////////////////

#include <cmath>

#include "comet/core/id/string_id.h"
#include "comet/core/serialization/math_serialization.h"

namespace comet {
namespace resource {
const StaticModelResource::TypeId StaticModelResource::kResourceTypeId{
    COMET_STRING_ID(StaticModelResource::kResourceTypeName.data())};

const SkeletalModelResource::TypeId SkeletalModelResource::kResourceTypeId{
    COMET_STRING_ID(SkeletalModelResource::kResourceTypeName.data())};

const SkeletonResource::TypeId SkeletonResource::kResourceTypeId{
    COMET_STRING_ID(SkeletonResource::kResourceTypeName.data())};

StaticModelResource::Id StaticModelResource::GetId() const noexcept {
  return Id{id};
}

SkeletalModelResource::Id SkeletalModelResource::GetId() const noexcept {
  return Id{id};
}

SkeletonResource::Id SkeletonResource::GetId() const noexcept { return Id{id}; }

namespace {
using namespace serialization;

// Keep the existing bulk vertex and index representation for cooked geometry.
template <typename A, typename T>
bool WriteArray(A& archive, const Array<T>& values) {
  const auto count{values.GetSize()};
  return count <= kU32Max && count <= kUSizeMax / sizeof(T) &&
         Serialize(archive, static_cast<u32>(count)) &&
         archive.WriteBytes(values.GetData(), count * sizeof(T));
}

template <typename T>
bool ReadArray(BinaryReader& archive, memory::Allocator* allocator,
               Array<T>& values) {
  u32 count{};
  if (!Deserialize(archive, count) ||
      count > archive.GetRemainingSize() / sizeof(T))
    return false;
  values = Array<T>{allocator};
  values.Resize(count);
  return archive.ReadBytes(values.GetData(), count * sizeof(T));
}

template <typename A, typename Mesh>
bool WriteMesh(A& archive, const Mesh& mesh) {
  return Serialize(archive, mesh.internal_id) &&
         Serialize(archive, mesh.type) &&
         Serialize(archive, mesh.local_center) &&
         Serialize(archive, mesh.local_max_extents) &&
         WriteArray(archive, mesh.vertices) &&
         WriteArray(archive, mesh.indices);
}

template <typename Model>
bool ValidateModel(const Model& model) {
  constexpr bool is_static{is_same_v<Model, StaticModelResource>};
  if (!model.GetId() || model.type_id != Model::kResourceTypeId ||
      model.descr.version != kModelResourceVersion ||
      model.nodes.GetSize() > kU32Max || model.meshes.GetSize() > kU32Max ||
      model.mesh_references.GetSize() > kU32Max)
    return false;
  for (usize i{0}; i < model.nodes.GetSize(); ++i) {
    const auto parent{model.nodes[i].parent_index};
    if (parent != kInvalidModelNodeIndex && parent >= i) return false;
    for (glm::length_t col{0}; col < 4; ++col) {
      for (glm::length_t row{0}; row < 4; ++row) {
        if (!std::isfinite(model.nodes[i].local[col][row])) return false;
      }
    }
  }
  for (usize i{0}; i < model.meshes.GetSize(); ++i) {
    const auto& mesh{model.meshes[i]};
    if (mesh.resource_id != model.id || mesh.internal_id != i + 1 ||
        (mesh.type != geometry::MeshType::Static &&
         (is_static || mesh.type != geometry::MeshType::Skinned)))
      return false;
    for (const auto index : mesh.indices)
      if (index >= mesh.vertices.GetSize()) return false;
  }
  for (const auto& reference : model.mesh_references) {
    if (reference.node_index >= model.nodes.GetSize() ||
        reference.mesh_index >= model.meshes.GetSize())
      return false;
  }
  return true;
}

template <typename A, typename Model>
bool WriteModel(A& archive, const Model& model) {
  if (!Serialize(archive, kModelResourceVersion) ||
      !Serialize(archive, model.id))
    return false;
  if constexpr (is_same_v<Model, SkeletalModelResource>) {
    if (!Serialize(archive, model.skeleton_id)) return false;
  }
  if (!Serialize(archive, static_cast<u32>(model.meshes.GetSize())) ||
      !Serialize(archive, static_cast<u32>(model.nodes.GetSize())) ||
      !Serialize(archive, static_cast<u32>(model.mesh_references.GetSize())))
    return false;
  for (const auto& mesh : model.meshes)
    if (!WriteMesh(archive, mesh)) return false;
  for (const auto& node : model.nodes)
    if (!Serialize(archive, node.parent_index) ||
        !Serialize(archive, node.local) || !WriteArray(archive, node.name))
      return false;
  for (const auto& reference : model.mesh_references)
    if (!Serialize(archive, reference.node_index) ||
        !Serialize(archive, reference.mesh_index) ||
        !Serialize(archive, GetRaw(reference.material_resource_id)))
      return false;
  return true;
}

template <typename Model>
ResourceFile PackModel(const Model& model, CompressionMode compression_mode,
                       memory::Allocator* allocator) {
  if (!ValidateModel(model)) return {};
  SizeArchive size{};
  if (!WriteModel(size, model) ||
      (compression_mode == CompressionMode::Lz4 &&
       size.GetOffset() > static_cast<usize>(kS32Max)))
    return {};
  Array<u8> data{allocator};
  data.Resize(size.GetOffset());
  BinaryWriter writer{data.GetData(), data.GetSize()};
  if (!WriteModel(writer, model)) return {};

  ResourceFile file{};
  file.resource_id = model.id;
  file.resource_type_id = Model::kResourceTypeId;
  file.compression_mode = compression_mode;
  file.descr = Array<u8>{allocator};
  file.data = Array<u8>{allocator};
  PackPodResourceDescr(model.descr, file);
  PackResourceData(data, file);
  if (file.data.IsEmpty() || file.descr.IsEmpty()) return {};
  return file;
}

template <typename Model, typename Mesh>
bool UnpackModel(const ResourceFile& file, memory::Allocator* scratch_allocator,
                 memory::Allocator* allocator, Model* out) {
  if (out == nullptr || file.resource_type_id != Model::kResourceTypeId ||
      file.descr_size != sizeof(u32) ||
      file.packed_descr_size != file.descr.GetSize() ||
      file.packed_data_size != file.data.GetSize() || file.data_size == 0 ||
      file.data.IsEmpty() || file.descr.IsEmpty() ||
      (file.compression_mode != CompressionMode::None &&
       file.compression_mode != CompressionMode::Lz4) ||
      (file.compression_mode == CompressionMode::None &&
       (file.descr_size != file.packed_descr_size ||
        file.data_size != file.packed_data_size))) {
    return false;
  }

  Model model{};
  if (file.compression_mode == CompressionMode::Lz4) {
    if (!TryDecompressLz4(file.descr.GetData(), file.descr.GetSize(),
                          sizeof(model.descr),
                          reinterpret_cast<u8*>(&model.descr))) {
      return false;
    }
  } else {
    memory::CopyMemory(&model.descr, file.descr.GetData(), sizeof(model.descr));
  }

  if (model.descr.version != kModelResourceVersion) return false;

  Array<u8> data{scratch_allocator};
  const u8* bytes{file.data.GetData()};

  if (file.compression_mode == CompressionMode::Lz4) {
    // LZ4 uses signed 32-bit sizes and cannot expand by more than 256x.
    if (file.data_size > static_cast<usize>(kS32Max) ||
        file.data_size / 256 > file.packed_data_size) {
      return false;
    }

    data.Resize(file.data_size);
    if (!TryDecompressLz4(bytes, file.packed_data_size, file.data_size,
                          data.GetData())) {
      return false;
    }

    bytes = data.GetData();
  }

  BinaryReader reader{bytes, file.data_size};
  u32 version{}, mesh_count{}, node_count{}, reference_count{};
  if (!Deserialize(reader, version) || version != kModelResourceVersion ||
      !Deserialize(reader, model.id) ||
      (file.resource_id != kInvalidRawResourceId &&
       file.resource_id != model.id)) {
    return false;
  }

  model.type_id = file.resource_type_id;
  if constexpr (is_same_v<Model, SkeletalModelResource>) {
    if (!Deserialize(reader, model.skeleton_id)) return false;
  }

  if (!Deserialize(reader, mesh_count) || !Deserialize(reader, node_count) ||
      !Deserialize(reader, reference_count)) {
    return false;
  }

  // Bound allocation by the minimum encoded size before reading any records.
  constexpr usize kMeshMinSize{sizeof(RawResourceId) + sizeof(u8) +
                               6 * sizeof(f32) + 2 * sizeof(u32)};
  constexpr usize kNodeMinSize{2 * sizeof(u32) + 16 * sizeof(f32)};
  constexpr usize kReferenceSize{2 * sizeof(u32) + sizeof(RawResourceId)};

  auto remaining{reader.GetRemainingSize()};
  if (mesh_count > remaining / kMeshMinSize) return false;

  remaining -= mesh_count * kMeshMinSize;
  if (node_count > remaining / kNodeMinSize) return false;

  remaining -= node_count * kNodeMinSize;
  if (reference_count > remaining / kReferenceSize) return false;

  model.meshes = Array<Mesh>::WithCapacity(allocator, mesh_count);

  for (u32 i{0}; i < mesh_count; ++i) {
    auto& mesh{model.meshes.EmplaceLast()};
    mesh.resource_id = model.id;

    if (!Deserialize(reader, mesh.internal_id) ||
        !Deserialize(reader, mesh.type) ||
        !Deserialize(reader, mesh.local_center) ||
        !Deserialize(reader, mesh.local_max_extents) ||
        !ReadArray(reader, allocator, mesh.vertices) ||
        !ReadArray(reader, allocator, mesh.indices))
      return false;
  }

  model.nodes = Array<ModelNode>::WithCapacity(allocator, node_count);
  for (u32 i{0}; i < node_count; ++i) {
    auto& node{model.nodes.EmplaceLast()};
    if (!Deserialize(reader, node.parent_index) ||
        !Deserialize(reader, node.local) ||
        !ReadArray(reader, allocator, node.name)) {
      return false;
    }
  }

  model.mesh_references =
      Array<ModelMeshReference>::WithCapacity(allocator, reference_count);

  for (u32 i{0}; i < reference_count; ++i) {
    auto& reference{model.mesh_references.EmplaceLast()};
    RawResourceId material_id{};

    if (!Deserialize(reader, reference.node_index) ||
        !Deserialize(reader, reference.mesh_index) ||
        !Deserialize(reader, material_id)) {
      return false;
    }

    reference.material_resource_id = MaterialResourceId{material_id};
  }

  if (reader.GetRemainingSize() != 0 || !ValidateModel(model)) return false;

  *out = std::move(model);
  return true;
}
}  // namespace

const StaticMeshResource* TryResolveStaticMesh(
    const StaticModelResource& model, u32 mesh_id,
    MaterialResourceId& material_id) {
  if (mesh_id == 0 || mesh_id > model.meshes.GetSize()) return nullptr;

  const auto index{mesh_id - 1};
  const auto& mesh{model.meshes[index]};
  if (mesh.internal_id != mesh_id || mesh.type != geometry::MeshType::Static) {
    return nullptr;
  }

  bool found{false};
  MaterialResourceId material{};

  for (const auto& reference : model.mesh_references) {
    if (reference.mesh_index != index) continue;
    if (found && material != reference.material_resource_id) return nullptr;

    material = reference.material_resource_id;
    found = true;
  }

  if (!found) return nullptr;

  material_id = material;
  return &mesh;
}

const SkinnedMeshResource* TryResolveSkinnedMesh(
    const SkeletalModelResource& model, u32 mesh_id,
    MaterialResourceId& material_id) {
  if (mesh_id == 0 || mesh_id > model.meshes.GetSize()) return nullptr;

  const auto index{mesh_id - 1};
  const auto& mesh{model.meshes[index]};
  if (mesh.internal_id != mesh_id || mesh.type != geometry::MeshType::Skinned) {
    return nullptr;
  }

  bool found{false};
  MaterialResourceId material{};

  for (const auto& reference : model.mesh_references) {
    if (reference.mesh_index != index) continue;
    if (found && material != reference.material_resource_id) return nullptr;

    material = reference.material_resource_id;
    found = true;
  }

  if (!found) return nullptr;

  material_id = material;
  return &mesh;
}

usize GetMeshSize(const StaticMeshResource& resource) {
  SizeArchive archive{};
  return WriteMesh(archive, resource) ? archive.GetOffset() : 0;
}

usize GetMeshSize(const SkinnedMeshResource& resource) {
  SizeArchive archive{};
  return WriteMesh(archive, resource) ? archive.GetOffset() : 0;
}

usize GetModelSize(const StaticModelResource& resource) {
  SizeArchive archive{};
  return WriteModel(archive, resource) ? archive.GetOffset() : 0;
}

usize GetModelSize(const SkeletalModelResource& resource) {
  SizeArchive archive{};
  return WriteModel(archive, resource) ? archive.GetOffset() : 0;
}

usize GetSkeletonJointSize() {
  return sizeof(geometry::SkeletonJointId) +
         sizeof(geometry::SkeletonJointIndex) + sizeof(math::Mat4);
}

usize GetSkeletonSize(const SkeletonResource& resource) {
  return sizeof(RawResourceId) + sizeof(ResourceTypeId) +
         sizeof(geometry::SkeletonId) + sizeof(usize) +
         resource.skeleton.joints.GetSize() * GetSkeletonJointSize();
}

ResourceFile PackStaticModelResource(const StaticModelResource& resource,
                                     CompressionMode compression_mode,
                                     memory::Allocator* allocator) {
  return PackModel(resource, compression_mode, allocator);
}

ResourceFile PackSkeletalModelResource(const SkeletalModelResource& resource,
                                       CompressionMode compression_mode,
                                       memory::Allocator* allocator) {
  return PackModel(resource, compression_mode, allocator);
}

ResourceFile PackSkeletonResource(const SkeletonResource& resource,
                                  CompressionMode compression_mode,
                                  memory::Allocator* allocator) {
  COMET_ASSERT(allocator != nullptr, "resource::PackSkeletonResource",
               "allocator is null");
  COMET_ASSERT(resource.type_id == SkeletonResource::kResourceTypeId,
               "SkeletonResourceHandler::Pack",
               "skeleton resource type id is invalid", "resource_type_id",
               resource.type_id, "expected_type_id",
               SkeletonResource::kResourceTypeId);

  ResourceFile file{};
  file.resource_id = resource.id;
  file.resource_type_id = SkeletonResource::kResourceTypeId;
  file.compression_mode = compression_mode;
  file.descr = Array<u8>{allocator};
  file.data = Array<u8>{allocator};

  Array<u8> data{allocator};
  data.Resize(GetSkeletonSize(resource));

  auto* buffer{data.GetData()};
  usize cursor{0};

  memory::CopyMemory(&buffer[cursor], &resource.id, sizeof(RawResourceId));
  cursor += sizeof(RawResourceId);

  memory::CopyMemory(&buffer[cursor], &resource.type_id,
                     sizeof(ResourceTypeId));
  cursor += sizeof(ResourceTypeId);

  memory::CopyMemory(&buffer[cursor], &resource.skeleton.id,
                     sizeof(geometry::SkeletonId));
  cursor += sizeof(geometry::SkeletonId);

  const auto joint_count{resource.skeleton.joints.GetSize()};
  memory::CopyMemory(&buffer[cursor], &joint_count, sizeof(joint_count));
  cursor += sizeof(joint_count);

  for (const auto& joint : resource.skeleton.joints) {
    memory::CopyMemory(&buffer[cursor], &joint.id,
                       sizeof(geometry::SkeletonJointId));
    cursor += sizeof(geometry::SkeletonJointId);

    memory::CopyMemory(&buffer[cursor], &joint.parent_index,
                       sizeof(geometry::SkeletonJointIndex));
    cursor += sizeof(geometry::SkeletonJointIndex);

    memory::CopyMemory(&buffer[cursor], &joint.bind_pose_inv,
                       sizeof(math::Mat4));
    cursor += sizeof(math::Mat4);
  }

  COMET_ASSERT(cursor == data.GetSize(), "SkeletonResourceHandler::Pack",
               "packed skeleton size mismatch", "cursor", cursor, "data_size",
               data.GetSize());

  PackPodResourceDescr(resource.descr, file);
  PackResourceData(data, file);
  return file;
}

bool UnpackStaticModelResource(const ResourceFile& file,
                               memory::Allocator* scratch_allocator,
                               memory::Allocator* payload_allocator,
                               StaticModelResource* resource) {
  return UnpackModel<StaticModelResource, StaticMeshResource>(
      file, scratch_allocator, payload_allocator, resource);
}

bool UnpackSkeletalModelResource(const ResourceFile& file,
                                 memory::Allocator* scratch_allocator,
                                 memory::Allocator* payload_allocator,
                                 SkeletalModelResource* resource) {
  return UnpackModel<SkeletalModelResource, SkinnedMeshResource>(
      file, scratch_allocator, payload_allocator, resource);
}

void UnpackSkeletonResource(const ResourceFile& file,
                            memory::Allocator* scratch_allocator,
                            memory::Allocator* payload_allocator,
                            SkeletonResource* resource) {
  COMET_ASSERT(resource != nullptr, "SkeletonResourceHandler::Unpack",
               "skeleton resource is null");

  if (file.descr_size != sizeof(SkeletonResourceDescr) ||
      file.packed_descr_size != file.descr.GetSize() || file.descr.IsEmpty())
    return;
  if (file.compression_mode == CompressionMode::Lz4) {
    if (!TryDecompressLz4(file.descr.GetData(), file.descr.GetSize(),
                          sizeof(resource->descr),
                          reinterpret_cast<u8*>(&resource->descr)))
      return;
  } else if (file.compression_mode == CompressionMode::None &&
             file.descr.GetSize() == sizeof(resource->descr)) {
    memory::CopyMemory(&resource->descr, file.descr.GetData(),
                       sizeof(resource->descr));
  } else {
    return;
  }
  if (resource->descr.version != SkeletonResourceDescr::kVersion) return;

  Array<u8> data{scratch_allocator};
  UnpackResourceData(file, data);

  const auto* buffer{data.GetData()};
  usize cursor{0};

  memory::CopyMemory(&resource->id, &buffer[cursor], sizeof(RawResourceId));
  cursor += sizeof(RawResourceId);

  memory::CopyMemory(&resource->type_id, &buffer[cursor],
                     sizeof(ResourceTypeId));
  cursor += sizeof(ResourceTypeId);
  COMET_ASSERT(resource->type_id == SkeletonResource::kResourceTypeId,
               "SkeletonResourceHandler::Unpack",
               "skeleton resource type id is invalid", "resource_type_id",
               resource->type_id, "expected_type_id",
               SkeletonResource::kResourceTypeId);

  memory::CopyMemory(&resource->skeleton.id, &buffer[cursor],
                     sizeof(geometry::SkeletonId));
  cursor += sizeof(geometry::SkeletonId);

  usize joint_count{0};
  memory::CopyMemory(&joint_count, &buffer[cursor], sizeof(joint_count));
  cursor += sizeof(joint_count);

  auto* allocator{payload_allocator};
  resource->skeleton.joints =
      Array<geometry::SkeletonJoint>::WithCapacity(allocator, joint_count);

  for (usize i{0}; i < joint_count; ++i) {
    auto& joint{resource->skeleton.joints.EmplaceLast()};

    memory::CopyMemory(&joint.id, &buffer[cursor],
                       sizeof(geometry::SkeletonJointId));
    cursor += sizeof(geometry::SkeletonJointId);

    memory::CopyMemory(&joint.parent_index, &buffer[cursor],
                       sizeof(geometry::SkeletonJointIndex));
    cursor += sizeof(geometry::SkeletonJointIndex);

    memory::CopyMemory(&joint.bind_pose_inv, &buffer[cursor],
                       sizeof(math::Mat4));
    cursor += sizeof(math::Mat4);
  }

  COMET_ASSERT(cursor == data.GetSize(), "SkeletonResourceHandler::Unpack",
               "unpacked skeleton size mismatch", "cursor", cursor, "data_size",
               data.GetSize());
}
}  // namespace resource
}  // namespace comet
