// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/model/model_resource.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/id/string_id.h"
#include "comet/core/math/geometry.h"
#include "comet/core/type_trait.h"
#include "comet/data/resource/model/mesh_subasset_id.h"
#include "comet/data/resource/prism/prism_resource.h"

namespace comet {
namespace resource {
const StaticModelResource::TypeId StaticModelResource::kResourceTypeId{
    COMET_STRING_ID(kResourceTypeName.data())};

const SkeletalModelResource::TypeId SkeletalModelResource::kResourceTypeId{
    COMET_STRING_ID(kResourceTypeName.data())};

const SkeletonResource::TypeId SkeletonResource::kResourceTypeId{
    COMET_STRING_ID(kResourceTypeName.data())};

StaticModelResource::Id StaticModelResource::GetId() const noexcept {
  return Id{id};
}

SkeletalModelResource::Id SkeletalModelResource::GetId() const noexcept {
  return Id{id};
}

SkeletonResource::Id SkeletonResource::GetId() const noexcept { return Id{id}; }

namespace {
using namespace serialization;

template <typename Model>
bool ValidateModelHeader(const Model& model) {
  if (!model.GetId() || model.type_id != Model::kResourceTypeId) return false;
  return ValidatePrism(static_cast<const typename Model::Data&>(model));
}

bool ValidateModelNodes(const Array<ModelNode>& nodes) {
  for (usize i{0}; i < nodes.GetSize(); ++i) {
    const auto parent{nodes[i].parent_index};
    if (parent != kInvalidModelNodeIndex && parent >= i) return false;
    if (!math::IsFinite(nodes[i].local)) return false;
  }

  return true;
}

template <typename Model>
bool ValidateModelGeometry(const Model& model) {
  constexpr bool is_static{is_same_v<Model, StaticModelResource>};
  for (usize i{0}; i < model.meshes.GetSize(); ++i) {
    const auto& mesh{model.meshes[i]};

    // MeshData stores the mesh's local ID.
    // The native wrapper also stores the owning model's resource_id, restored
    // from model.id when loading.
    if (!ValidatePrism(static_cast<const MeshData&>(mesh))) return false;
    if (mesh.resource_id != model.id ||
        !IsValidMeshSubassetId(mesh.internal_id)) {
      return false;
    }

    // Rigs can contain both rigid and skinned geometry.
    if (is_static && mesh.type != geometry::MeshType::Static) return false;

    for (const auto index : mesh.indices) {
      if (index >= mesh.vertices.GetSize()) return false;
    }
  }

  for (const auto& reference : model.mesh_references) {
    if (reference.node_index >= model.nodes.GetSize() ||
        reference.mesh_index >= model.meshes.GetSize()) {
      return false;
    }
  }

  return true;
}

template <typename Model>
bool ValidateModel(const Model& model) {
  if (!ValidateModelHeader(model)) return false;
  if (!ValidateModelNodes(model.nodes)) return false;
  return ValidateModelGeometry(model);
}

template <typename Model>
bool BuildMeshLookup(
    const Model& model, memory::Allocator* allocator, ModelMeshLookup& lookup) {
  lookup = ModelMeshLookup{allocator};

  if (model.meshes.IsEmpty()) return true;

  lookup.Reserve(model.meshes.GetSize());

  for (u32 i{0}; i < model.meshes.GetSize(); ++i) {
    const auto id{model.meshes[i].internal_id};
    if (lookup.TryGet(id)) return false;

    lookup.Set(id, ModelMeshBinding{.mesh_index = i});
  }

  for (const auto& ref : model.mesh_references) {
    auto& binding{lookup.Get(model.meshes[ref.mesh_index].internal_id)};

    if (binding.referenced && binding.material != ref.material_resource_id) {
      binding.ambiguous = true;
    }

    binding.material = ref.material_resource_id;
    binding.referenced = true;
  }

  return true;
}

template <typename Model>
ResourceFile PackModel(
    const Model& model, CompressionMode compression_mode,
    memory::Allocator* allocator) {
  if (!allocator || !ValidateModel(model)) return {};

  ModelMeshLookup lookup{};
  if (!BuildMeshLookup(model, allocator, lookup)) return {};

  return internal::PackValidatedPrismValue(
      model, static_cast<const typename Model::Data&>(model), compression_mode,
      allocator);
}

template <typename Model>
bool TryUnpackModel(
    const ResourceFile& file, memory::Allocator* scratch,
    memory::Allocator* allocator, Model* out) {
  if (!out) return false;

  Model model{};
  if (!internal::TryReadPrismValue(
          file, scratch, allocator, model,
          static_cast<typename Model::Data&>(model),
          GetPrismRecordLimits(file, kU32Max))) {
    return false;
  }

  for (auto& mesh : model.meshes) mesh.resource_id = model.id;
  if (!ValidateModel(model)) return false;
  if (!BuildMeshLookup(model, allocator, model.mesh_lookup)) return false;

  *out = std::move(model);
  return true;
}

template <typename Model>
  requires(
      is_same_v<Model, StaticModelResource> ||
      is_same_v<Model, SkeletalModelResource>)
auto TryResolveMesh(
    const Model& model, u32 id, geometry::MeshType type,
    MaterialResourceId& material) -> decltype(model.meshes.GetData()) {
  if (!IsValidMeshSubassetId(id)) return nullptr;

  const auto* binding{model.mesh_lookup.TryGet(id)};
  if (!binding ||
      !binding->referenced ||
      binding->ambiguous ||
      binding->mesh_index >= model.meshes.GetSize()) {
    return nullptr;
  }

  const auto& mesh{model.meshes[binding->mesh_index]};
  if (mesh.type != type || mesh.internal_id != id) return nullptr;

  material = binding->material;
  return &mesh;
}
}  // namespace

const StaticMeshResource* TryResolveStaticMesh(
    const StaticModelResource& model, u32 mesh_id,
    MaterialResourceId& material_id) {
  return TryResolveMesh(
      model, mesh_id, geometry::MeshType::Static, material_id);
}

const MeshResource* TryResolveStaticMesh(
    const SkeletalModelResource& model, u32 mesh_id,
    MaterialResourceId& material_id) {
  return TryResolveMesh(
      model, mesh_id, geometry::MeshType::Static, material_id);
}

const SkinnedMeshResource* TryResolveSkinnedMesh(
    const SkeletalModelResource& model, u32 mesh_id,
    MaterialResourceId& material_id) {
  return TryResolveMesh(
      model, mesh_id, geometry::MeshType::Skinned, material_id);
}

usize GetMeshSize(const StaticMeshResource& resource) {
  SizeArchive archive{};
  return Serialize(archive, resource) ? archive.GetOffset() : 0;
}

usize GetMeshSize(const SkinnedMeshResource& resource) {
  SizeArchive archive{};
  return Serialize(archive, resource) ? archive.GetOffset() : 0;
}

usize GetModelSize(const StaticModelResource& resource) {
  return internal::RecordSize(
      resource, static_cast<const StaticModelData&>(resource));
}

usize GetModelSize(const SkeletalModelResource& resource) {
  return internal::RecordSize(
      resource, static_cast<const SkeletalModelData&>(resource));
}

usize GetSkeletonJointSize() {
  SizeArchive size{};
  return Serialize(size, geometry::SkeletonJoint{}) ? size.GetOffset() : 0;
}

usize GetSkeletonSize(const SkeletonResource& resource) {
  return internal::RecordSize(resource, resource.skeleton);
}

ResourceFile PackStaticModelResource(
    const StaticModelResource& resource, CompressionMode compression_mode,
    memory::Allocator* allocator) {
  return PackModel(resource, compression_mode, allocator);
}

ResourceFile PackSkeletalModelResource(
    const SkeletalModelResource& resource, CompressionMode compression_mode,
    memory::Allocator* allocator) {
  return PackModel(resource, compression_mode, allocator);
}

namespace {
bool ValidateSkeleton(const SkeletonResource& resource) {
  if (resource.skeleton.id != resource.id) return false;

  const auto& joints{resource.skeleton.joints};
  if (!ValidatePrism(resource.skeleton)) return false;

  for (usize i{0}; i < joints.GetSize(); ++i) {
    if (!math::IsFinite(joints[i].bind_pose_inv)) return false;

    const auto parent{joints[i].parent_index};
    if (parent != geometry::kInvalidSkeletonJointIndex && parent >= i) {
      return false;
    }
  }

  return true;
}
}  // namespace

ResourceFile PackSkeletonResource(
    const SkeletonResource& resource, CompressionMode mode,
    memory::Allocator* allocator) {
  if (!ValidateSkeleton(resource)) return {};
  return internal::PackValidatedPrismValue(
      resource, resource.skeleton, mode, allocator);
}

bool TryUnpackStaticModelResource(
    const ResourceFile& file, memory::Allocator* scratch_allocator,
    memory::Allocator* payload_allocator, StaticModelResource* resource) {
  return TryUnpackModel(file, scratch_allocator, payload_allocator, resource);
}

bool TryUnpackSkeletalModelResource(
    const ResourceFile& file, memory::Allocator* scratch_allocator,
    memory::Allocator* payload_allocator, SkeletalModelResource* resource) {
  return TryUnpackModel(file, scratch_allocator, payload_allocator, resource);
}

bool TryUnpackSkeletonResource(
    const ResourceFile& file, memory::Allocator* scratch,
    memory::Allocator* allocator, SkeletonResource* out) {
  if (!out) return false;

  SkeletonResource decoded{};
  if (!internal::TryReadPrismValue(
          file, scratch, allocator, decoded, decoded.skeleton,
          GetPrismRecordLimits(file, geometry::kInvalidSkeletonJointIndex))) {
    return false;
  }

  if (!ValidateSkeleton(decoded)) return false;
  *out = std::move(decoded);

  return true;
}
}  // namespace resource
}  // namespace comet
