// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_MODEL_MODEL_RESOURCE_H_
#define COMET_DATA_RESOURCE_MODEL_MODEL_RESOURCE_H_

#include "comet/core/container/array.h"
#include "comet/core/container/map.h"
#include "comet/core/essentials.h"
#include "comet/core/math/vector.h"
#include "comet/data/geometry/mesh.h"
#include "comet/data/geometry/skeleton.h"
#include "comet/data/resource/material/material_resource.h"
#include "comet/data/resource/model/model_data.h"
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

using ModelNodeIndex = u32;
constexpr ModelNodeIndex kInvalidModelNodeIndex{kU32Max};

// Derived once from the cooked mesh and reference tables.
// Indices address arrays inside this import only.
// IDs are local to the source asset.
struct ModelMeshBinding {
  u32 mesh_index{kU32Max};
  MaterialResourceId material{};
  bool referenced{false};
  bool ambiguous{false};
};

using ModelMeshLookup = Map<u32, ModelMeshBinding>;

struct StaticModelResource : Resource, StaticModelData {
  using Id = StaticModelResourceId;
  using TypeId = ResourceTypeId;
  using TypeName = ResourceTypeName;

  static constexpr TypeName kResourceTypeName{"static_model"};
  static const TypeId kResourceTypeId;

  using Data = StaticModelData;
  ModelMeshLookup mesh_lookup{};

  [[nodiscard]] Id GetId() const noexcept;
};

[[nodiscard]] const StaticMeshResource* TryResolveStaticMesh(
    const StaticModelResource& model, u32 mesh_id,
    MaterialResourceId& material_id);

struct SkeletalModelResource : Resource, SkeletalModelData {
  using Id = SkeletalModelResourceId;
  using TypeId = ResourceTypeId;
  using TypeName = ResourceTypeName;

  static constexpr TypeName kResourceTypeName{"skeletal_model"};
  static const TypeId kResourceTypeId;

  using Data = SkeletalModelData;
  ModelMeshLookup mesh_lookup{};

  [[nodiscard]] Id GetId() const noexcept;
};

// The container describes the imported hierarchy. Only the mesh type
// determines whether a particular attachment needs a skinning palette.
[[nodiscard]] const MeshResource* TryResolveStaticMesh(
    const SkeletalModelResource& model, u32 mesh_id,
    MaterialResourceId& material_id);

[[nodiscard]] const SkinnedMeshResource* TryResolveSkinnedMesh(
    const SkeletalModelResource& model, u32 mesh_id,
    MaterialResourceId& material_id);

struct SkeletonResource : Resource {
  using Id = SkeletonResourceId;
  using TypeId = ResourceTypeId;
  using TypeName = ResourceTypeName;

  static constexpr TypeName kResourceTypeName{"skeleton"};
  static const TypeId kResourceTypeId;

  geometry::Skeleton skeleton{};

  [[nodiscard]] Id GetId() const noexcept;
};

[[nodiscard]] usize GetMeshSize(const StaticMeshResource& resource);
[[nodiscard]] usize GetModelSize(const StaticModelResource& resource);

[[nodiscard]] usize GetMeshSize(const SkinnedMeshResource& resource);
[[nodiscard]] usize GetModelSize(const SkeletalModelResource& resource);

[[nodiscard]] usize GetSkeletonJointSize();
[[nodiscard]] usize GetSkeletonSize(const SkeletonResource& resource);

[[nodiscard]] ResourceFile PackStaticModelResource(
    const StaticModelResource& resource, CompressionMode compression_mode,
    memory::Allocator* allocator);

[[nodiscard]] ResourceFile PackSkeletalModelResource(
    const SkeletalModelResource& resource, CompressionMode compression_mode,
    memory::Allocator* allocator);

[[nodiscard]] ResourceFile PackSkeletonResource(
    const SkeletonResource& resource, CompressionMode compression_mode,
    memory::Allocator* allocator);

[[nodiscard]] bool TryUnpackStaticModelResource(
    const ResourceFile& file, memory::Allocator* scratch_allocator,
    memory::Allocator* payload_allocator, StaticModelResource* resource);

[[nodiscard]] bool TryUnpackSkeletalModelResource(
    const ResourceFile& file, memory::Allocator* scratch_allocator,
    memory::Allocator* payload_allocator, SkeletalModelResource* resource);

[[nodiscard]] bool TryUnpackSkeletonResource(
    const ResourceFile& file, memory::Allocator* scratch_allocator,
    memory::Allocator* payload_allocator, SkeletonResource* resource);
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_MODEL_MODEL_RESOURCE_H_
