// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/model/model_resource.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/compression/compression.h"
#include "comet/core/id/string_id.h"
#include "comet/core/math/math_scalar.h"
#include "comet/core/type_trait.h"
#include "comet/data/resource/resource_archive.h"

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
  return count <= kU32Max &&
         count <= kUSizeMax / sizeof(T) &&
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
  if (!model.GetId() ||
      model.type_id != Model::kResourceTypeId ||
      model.descr.version != kModelResourceVersion ||
      model.nodes.GetSize() > kU32Max ||
      model.meshes.GetSize() > kU32Max ||
      model.mesh_references.GetSize() > kU32Max)
    return false;
  for (usize i{0}; i < model.nodes.GetSize(); ++i) {
    const auto parent{model.nodes[i].parent_index};
    if (parent != kInvalidModelNodeIndex && parent >= i) return false;
    for (glm::length_t col{0}; col < 4; ++col) {
      for (glm::length_t row{0}; row < 4; ++row) {
        if (!math::IsFinite(model.nodes[i].local[col][row])) return false;
      }
    }
  }
  for (usize i{0}; i < model.meshes.GetSize(); ++i) {
    const auto& mesh{model.meshes[i]};
    if (mesh.resource_id != model.id ||
        !IsValidMeshSubassetId(mesh.internal_id) ||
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
  const ModelCounts counts{static_cast<u32>(model.meshes.GetSize()),
                           static_cast<u32>(model.nodes.GetSize()),
                           static_cast<u32>(model.mesh_references.GetSize())};
  if (!Serialize(archive, counts)) return false;
  for (const auto& mesh : model.meshes)
    if (!WriteMesh(archive, mesh)) return false;
  for (const auto& node : model.nodes)
    if (!Serialize(archive, node)) return false;
  for (const auto& reference : model.mesh_references)
    if (!Serialize(archive, reference)) return false;
  return true;
}

template <typename Model>
bool BuildMeshLookup(const Model& model, memory::Allocator* allocator,
                     ModelMeshLookup& lookup) {
  lookup = ModelMeshLookup{allocator};
  if (model.meshes.IsEmpty()) return true;
  lookup.Reserve(model.meshes.GetSize());
  for (u32 i{0}; i < model.meshes.GetSize(); ++i) {
    const auto id{model.meshes[i].internal_id};
    if (lookup.TryGet(id)) return false;
    lookup.Set(id, ModelMeshBinding{i});
  }
  for (const auto& ref : model.mesh_references) {
    auto& binding{lookup.Get(model.meshes[ref.mesh_index].internal_id)};
    if (binding.referenced && binding.material != ref.material_resource_id)
      binding.ambiguous = true;
    binding.material = ref.material_resource_id;
    binding.referenced = true;
  }
  return true;
}

template <typename Model>
ResourceFile PackModel(const Model& model, CompressionMode compression_mode,
                       memory::Allocator* allocator) {
  if (!allocator || !ValidateModel(model)) return {};
  ModelMeshLookup lookup{};
  if (!BuildMeshLookup(model, allocator, lookup)) return {};
  SizeArchive size{};
  if (!WriteModel(size, model) || (compression_mode == CompressionMode::Lz4 &&
                                   size.GetOffset() > kLz4MaxIntSize))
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
  if (!TryPackResourceBlocks(file, model.descr, data)) return {};
  return file;
}

bool CountsFitPayload(const ModelCounts& counts, usize remaining) {
  // Check minimum wire sizes before reserving any persistent storage.
  constexpr usize kMeshBytes{
      sizeof(RawResourceId) + sizeof(u8) + 6 * sizeof(f32) + 2 * sizeof(u32)};
  constexpr usize kNodeBytes{2 * sizeof(u32) + 16 * sizeof(f32)};
  constexpr usize kReferenceBytes{2 * sizeof(u32) + sizeof(RawResourceId)};
  if (counts.meshes > remaining / kMeshBytes) return false;
  remaining -= counts.meshes * kMeshBytes;
  if (counts.nodes > remaining / kNodeBytes) return false;
  remaining -= counts.nodes * kNodeBytes;
  return counts.references <= remaining / kReferenceBytes;
}

template <typename Model>
bool TryReadModelHeader(BinaryReader& reader, const ResourceFile& file,
                        Model& model, ModelCounts& counts) {
  u32 version{};
  if (!Deserialize(reader, version) ||
      version != kModelResourceVersion ||
      !Deserialize(reader, model.id))
    return false;
  if (file.resource_id != kInvalidRawResourceId && file.resource_id != model.id)
    return false;
  model.type_id = file.resource_type_id;
  if constexpr (is_same_v<Model, SkeletalModelResource>) {
    if (!Deserialize(reader, model.skeleton_id)) return false;
  }
  return Deserialize(reader, counts) &&
         CountsFitPayload(counts, reader.GetRemainingSize());
}

template <typename Mesh>
bool TryReadMeshes(BinaryReader& reader, RawResourceId id, u32 count,
                   Array<Mesh>& meshes) {
  auto* allocator{reader.GetAllocator()};
  meshes = Array<Mesh>::WithCapacity(allocator, count);
  for (u32 i{0}; i < count; ++i) {
    auto& mesh{meshes.EmplaceLast()};
    mesh.resource_id = id;
    if (!Deserialize(reader, mesh.internal_id) ||
        !Deserialize(reader, mesh.type) ||
        !Deserialize(reader, mesh.local_center) ||
        !Deserialize(reader, mesh.local_max_extents) ||
        !ReadArray(reader, allocator, mesh.vertices) ||
        !ReadArray(reader, allocator, mesh.indices))
      return false;
  }
  return true;
}

template <typename T>
bool TryReadRecords(BinaryReader& reader, u32 count, Array<T>& records) {
  records = Array<T>::WithCapacity(reader.GetAllocator(), count);
  for (u32 i{0}; i < count; ++i)
    if (!Deserialize(reader, records.EmplaceLast())) return false;
  return true;
}

template <typename Model>
bool TryReadModel(BinaryReader& reader, const ResourceFile& file,
                  Model& model) {
  ModelCounts counts{};
  if (!TryReadModelHeader(reader, file, model, counts)) return false;
  if (!TryReadMeshes(reader, model.id, counts.meshes, model.meshes))
    return false;
  if (!TryReadRecords(reader, counts.nodes, model.nodes)) return false;
  if (!TryReadRecords(reader, counts.references, model.mesh_references))
    return false;
  return reader.GetRemainingSize() == 0 && ValidateModel(model);
}

template <typename Model>
bool TryUnpackModel(const ResourceFile& file, memory::Allocator* scratch,
                    memory::Allocator* allocator, Model* out) {
  if (!out ||
      !scratch ||
      !allocator ||
      file.resource_type_id != Model::kResourceTypeId)
    return false;
  Model model{};
  if (!TryReadResourceDescriptor(file, model.descr) ||
      model.descr.version != kModelResourceVersion)
    return false;

  ResourcePayload data{scratch};
  if (!data.TryRead(file)) return false;
  BinaryReader reader{data.GetData(), data.GetSize(), allocator, data.GetSize(),
                      data.GetSize()};
  if (!TryReadModel(reader, file, model)) return false;
  if (!BuildMeshLookup(model, allocator, model.mesh_lookup)) return false;
  *out = std::move(model);
  return true;
}

template <typename Model>
  requires(is_same_v<Model, StaticModelResource> ||
           is_same_v<Model, SkeletalModelResource>)
auto TryResolveMesh(const Model& model, u32 id, MaterialResourceId& material)
    -> decltype(model.meshes.GetData()) {
  constexpr auto kType{is_same_v<Model, StaticModelResource>
                           ? geometry::MeshType::Static
                           : geometry::MeshType::Skinned};
  if (!IsValidMeshSubassetId(id)) return nullptr;

  const auto* binding{model.mesh_lookup.TryGet(id)};
  if (!binding ||
      !binding->referenced ||
      binding->ambiguous ||
      binding->mesh_index >= model.meshes.GetSize()) {
    return nullptr;
  }

  const auto& mesh{model.meshes[binding->mesh_index]};
  if (mesh.type != kType || mesh.internal_id != id) return nullptr;

  material = binding->material;
  return &mesh;
}
}  // namespace

const StaticMeshResource* TryResolveStaticMesh(
    const StaticModelResource& model, u32 mesh_id,
    MaterialResourceId& material_id) {
  return TryResolveMesh(model, mesh_id, material_id);
}

const SkinnedMeshResource* TryResolveSkinnedMesh(
    const SkeletalModelResource& model, u32 mesh_id,
    MaterialResourceId& material_id) {
  return TryResolveMesh(model, mesh_id, material_id);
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
  SizeArchive size{};
  return Serialize(size, geometry::SkeletonJoint{}) ? size.GetOffset() : 0;
}

usize GetSkeletonSize(const SkeletonResource& resource) {
  return internal::RecordSize(resource, resource.skeleton);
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

namespace {
bool ValidateSkeleton(const SkeletonResource& resource) {
  const auto& joints{resource.skeleton.joints};
  if (joints.GetSize() > geometry::kInvalidSkeletonJointIndex) return false;
  for (usize i{0}; i < joints.GetSize(); ++i) {
    const auto parent{joints[i].parent_index};
    if (parent != geometry::kInvalidSkeletonJointIndex && parent >= i)
      return false;
  }
  return true;
}
}  // namespace

ResourceFile PackSkeletonResource(const SkeletonResource& resource,
                                  CompressionMode mode,
                                  memory::Allocator* allocator) {
  if (!ValidateSkeleton(resource)) return {};
  return internal::PackRecord(resource, resource.skeleton, mode, allocator);
}

bool TryUnpackStaticModelResource(const ResourceFile& file,
                                  memory::Allocator* scratch_allocator,
                                  memory::Allocator* payload_allocator,
                                  StaticModelResource* resource) {
  return TryUnpackModel(file, scratch_allocator, payload_allocator, resource);
}

bool TryUnpackSkeletalModelResource(const ResourceFile& file,
                                    memory::Allocator* scratch_allocator,
                                    memory::Allocator* payload_allocator,
                                    SkeletalModelResource* resource) {
  return TryUnpackModel(file, scratch_allocator, payload_allocator, resource);
}

bool TryUnpackSkeletonResource(const ResourceFile& file,
                               memory::Allocator* scratch,
                               memory::Allocator* allocator,
                               SkeletonResource* out) {
  return internal::TryUnpackRecord(file, scratch, allocator, out,
                                   &SkeletonResource::skeleton,
                                   ValidateSkeleton);
}
}  // namespace resource
}  // namespace comet
