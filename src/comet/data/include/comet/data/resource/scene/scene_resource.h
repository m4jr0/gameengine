// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_SCENE_SCENE_RESOURCE_H_
#define COMET_DATA_RESOURCE_SCENE_SCENE_RESOURCE_H_

#include "comet/data/animation/animation_id.h"
#include "comet/data/resource/model/model_resource.h"
#include "comet/data/scene/scene_document.h"
#include "comet/data/scene/scene_entity_id.h"

namespace comet {
namespace resource {
struct SceneResourceTag {};
using SceneResourceId = ResourceIdT<SceneResourceTag>;
inline constexpr u32 kSceneResourceVersion{5};
inline constexpr u32 kSceneRootIndex{kU32Max};
inline constexpr u32 kMaxSceneEntityCount{1000000};

// Dense, parent-first layout. No authoring paths or runtime handles.
struct SceneResourceEntity {
  scene::SceneEntityId id{};
  u32 parent_index{kSceneRootIndex};
  scene::SceneTransform transform{};
};

// Sparse tables are ordered by entity index. Cross-references always use
// entity indices, never positions within another component table.
struct SceneResourceStaticModel {
  u32 entity_index{kSceneRootIndex};
  StaticModelResourceId model_id{};
};

struct SceneResourceMesh {
  u32 entity_index{kSceneRootIndex};
  StaticModelResourceId model_id{};
  u32 mesh_id{0};
};

struct SceneResourceSkeleton {
  u32 entity_index{kSceneRootIndex};
  SkeletonResourceId skeleton_id{};
};

struct SceneResourceSkinnedMesh {
  u32 entity_index{kSceneRootIndex};
  SkeletalModelResourceId model_id{};
  u32 mesh_id{0};
  u32 skeleton_index{kSceneRootIndex};
};

struct SceneResourceAnimation {
  u32 entity_index{kSceneRootIndex};
  animation::AnimationClipId clip_id{};
  f32 speed{1.0f};
  u8 loop_mode{0};
};

struct SceneResourceLight {
  u32 entity_index{kSceneRootIndex};
  scene::SceneLight data{};
};
struct SceneResourceCamera {
  u32 entity_index{kSceneRootIndex};
  scene::SceneCamera data{};
};

struct SceneResource : Resource {
  using Id = SceneResourceId;
  using TypeId = ResourceTypeId;
  using TypeName = ResourceTypeName;
  static constexpr TypeName kResourceTypeName{"scene"};
  static const TypeId kResourceTypeId;

  Array<SceneResourceEntity> entities{};
  Array<SceneResourceStaticModel> static_models{};
  Array<SceneResourceMesh> meshes{};
  Array<SceneResourceSkeleton> skeletons{};
  Array<SceneResourceSkinnedMesh> skinned_meshes{};
  Array<SceneResourceAnimation> animations{};
  Array<SceneResourceLight> lights{};
  Array<SceneResourceCamera> cameras{};
  Id GetId() const noexcept { return Id{id}; }
};

template <typename Row>
[[nodiscard]] const Row* FindSceneComponent(const Array<Row>& table,
                                            u32 entity_index) noexcept {
  usize first{0};
  usize last{table.GetSize()};
  while (first < last) {
    const auto mid{first + (last - first) / 2};
    if (table[mid].entity_index < entity_index)
      first = mid + 1;
    else
      last = mid;
  }
  return first < table.GetSize() && table[first].entity_index == entity_index
             ? &table[first]
             : nullptr;
}

[[nodiscard]] bool CookSceneResource(const scene::SceneDocument& document,
                                     SceneResourceId id,
                                     memory::Allocator* allocator,
                                     SceneResource& resource);
[[nodiscard]] ResourceFile PackSceneResource(const SceneResource& resource,
                                             memory::Allocator* allocator);
[[nodiscard]] bool TryUnpackSceneResource(const ResourceFile& file,
                                          memory::Allocator* scratch_allocator,
                                          memory::Allocator* payload_allocator,
                                          SceneResource& resource);

inline bool TryUnpackSceneResource(const ResourceFile& file,
                                   memory::Allocator* allocator,
                                   SceneResource& resource) {
  return TryUnpackSceneResource(file, allocator, allocator, resource);
}
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_SCENE_SCENE_RESOURCE_H_
