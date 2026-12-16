// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_MODEL_MODEL_RESOURCE_H_
#define COMET_DATA_RESOURCE_MODEL_MODEL_RESOURCE_H_

#include "comet/core/container/array.h"
#include "comet/core/essentials.h"
#include "comet/core/math/matrix.h"
#include "comet/core/math/vector.h"
#include "comet/data/geometry/mesh.h"
#include "comet/data/geometry/skeleton.h"
#include "comet/data/resource/material/material_resource.h"
#include "comet/data/resource/resource.h"
#include "comet/data/resource/resource_file.h"
#include "comet/data/resource/resource_id.h"

namespace comet {
namespace resource {
struct StaticModelResourceTag {};
struct SkeletalModelResourceTag {};
struct SkeletonResourceTag {};

using StaticModelResourceId = ResourceIdT<StaticModelResourceTag>;
using SkeletalModelResourceId = ResourceIdT<SkeletalModelResourceTag>;
using SkeletonResourceId = ResourceIdT<SkeletonResourceTag>;

struct MeshResource : InternalResource {
  geometry::MeshType type{geometry::MeshType::Unknown};
  math::Vec3 local_center{.0f};
  math::Vec3 local_max_extents{.0f};
  Array<geometry::Index> indices{};
  Array<geometry::SkinnedVertex> vertices{};
};

struct StaticMeshResource : MeshResource {};
// Skinned vertices are cooked in model space; rigid vertices remain node-local.
struct SkinnedMeshResource : MeshResource {};

using ModelNodeIndex = u32;
constexpr ModelNodeIndex kInvalidModelNodeIndex{kU32Max};
constexpr u32 kModelResourceVersion{5};

// Nodes are stored parent-first. Names are UTF-8 bytes (not terminated).
struct ModelNode {
  ModelNodeIndex parent_index{kInvalidModelNodeIndex};
  math::Mat4 local{1.0f};
  Array<schar> name{};
};

struct ModelMeshReference {
  ModelNodeIndex node_index{kInvalidModelNodeIndex};
  u32 mesh_index{kU32Max};
  MaterialResourceId material_resource_id{};
};

struct StaticModelResourceDescr {
  u32 version{kModelResourceVersion};
};

struct StaticModelResource : Resource {
  using Id = StaticModelResourceId;
  using TypeId = ResourceTypeId;
  using TypeName = ResourceTypeName;

  static constexpr TypeName kResourceTypeName{"static_model"};
  static const TypeId kResourceTypeId;

  StaticModelResourceDescr descr{};
  Array<StaticMeshResource> meshes{};
  Array<ModelNode> nodes{};
  Array<ModelMeshReference> mesh_references{};

  Id GetId() const noexcept;
};

// Resolve a single static mesh and its imported material, independently of
// the node hierarchy. The returned mesh is borrowed from the loaded model.
// Ambiguous material bindings and unknown or unreferenced IDs are rejected.
[[nodiscard]] const StaticMeshResource* TryResolveStaticMesh(
    const StaticModelResource& model, u32 mesh_id,
    MaterialResourceId& material_id);

struct SkeletalModelResourceDescr {
  u32 version{kModelResourceVersion};
};

struct SkeletalModelResource : Resource {
  using Id = SkeletalModelResourceId;
  using TypeId = ResourceTypeId;
  using TypeName = ResourceTypeName;

  static constexpr TypeName kResourceTypeName{"skeletal_model"};
  static const TypeId kResourceTypeId;

  SkeletalModelResourceDescr descr{};
  geometry::SkeletonId skeleton_id{geometry::kInvalidSkeletonId};
  Array<SkinnedMeshResource> meshes{};
  Array<ModelNode> nodes{};
  Array<ModelMeshReference> mesh_references{};

  Id GetId() const noexcept;
};

[[nodiscard]] const SkinnedMeshResource* TryResolveSkinnedMesh(
    const SkeletalModelResource& model, u32 mesh_id,
    MaterialResourceId& material_id);

struct SkeletonResourceDescr {
  static constexpr u8 kVersion{1};
  u8 version{kVersion};
};

struct SkeletonResource : Resource {
  using Id = SkeletonResourceId;
  using TypeId = ResourceTypeId;
  using TypeName = ResourceTypeName;

  static constexpr TypeName kResourceTypeName{"skeleton"};
  static const TypeId kResourceTypeId;

  SkeletonResourceDescr descr{};
  geometry::Skeleton skeleton{};

  Id GetId() const noexcept;
};

usize GetMeshSize(const StaticMeshResource& resource);
usize GetModelSize(const StaticModelResource& resource);

usize GetMeshSize(const SkinnedMeshResource& resource);
usize GetModelSize(const SkeletalModelResource& resource);

usize GetSkeletonJointSize();
usize GetSkeletonSize(const SkeletonResource& resource);
ResourceFile PackStaticModelResource(const StaticModelResource& resource,
                                     CompressionMode compression_mode,
                                     memory::Allocator* allocator);

ResourceFile PackSkeletalModelResource(const SkeletalModelResource& resource,
                                       CompressionMode compression_mode,
                                       memory::Allocator* allocator);

ResourceFile PackSkeletonResource(const SkeletonResource& resource,
                                  CompressionMode compression_mode,
                                  memory::Allocator* allocator);

[[nodiscard]] bool UnpackStaticModelResource(const ResourceFile& file,
                               memory::Allocator* scratch_allocator,
                               memory::Allocator* payload_allocator,
                               StaticModelResource* resource);

[[nodiscard]] bool UnpackSkeletalModelResource(const ResourceFile& file,
                                 memory::Allocator* scratch_allocator,
                                 memory::Allocator* payload_allocator,
                                 SkeletalModelResource* resource);

void UnpackSkeletonResource(const ResourceFile& file,
                            memory::Allocator* scratch_allocator,
                            memory::Allocator* payload_allocator,
                            SkeletonResource* resource);
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_MODEL_MODEL_RESOURCE_H_
