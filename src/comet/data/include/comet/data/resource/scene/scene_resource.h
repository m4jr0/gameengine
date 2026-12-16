// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_SCENE_SCENE_RESOURCE_H_
#define COMET_DATA_RESOURCE_SCENE_SCENE_RESOURCE_H_

#include "comet/data/resource/model/model_resource.h"
#include "comet/data/scene/scene_document.h"
#include "comet/data/scene/scene_entity_id.h"

namespace comet {
namespace resource {
struct SceneResourceTag {};
using SceneResourceId = ResourceIdT<SceneResourceTag>;
inline constexpr u32 kSceneResourceVersion{2};
inline constexpr u32 kSceneRootIndex{kU32Max};
inline constexpr u32 kMaxSceneEntityCount{1000000};

// Dense, parent-first layout. No authoring paths or runtime handles.
struct SceneResourceEntity {
  scene::SceneEntityId id{};
  u32 parent_index{kSceneRootIndex};
  scene::SceneTransform transform{};
  StaticModelResourceId static_model_id{};
  StaticModelResourceId mesh_model_id{};
  // One-based source mesh ID; zero denotes no SceneMesh component.
  u32 mesh_id{0};
};

struct SceneResource : Resource {
  using Id = SceneResourceId;
  using TypeId = ResourceTypeId;
  using TypeName = ResourceTypeName;
  static constexpr TypeName kResourceTypeName{"scene"};
  static const TypeId kResourceTypeId;

  Array<SceneResourceEntity> entities{};
  Id GetId() const noexcept { return Id{id}; }
};

[[nodiscard]] bool CookSceneResource(const scene::SceneDocument& document,
                                     SceneResourceId id,
                                     memory::Allocator* allocator,
                                     SceneResource& resource);
[[nodiscard]] ResourceFile PackSceneResource(const SceneResource& resource,
                                              memory::Allocator* allocator);
[[nodiscard]] bool UnpackSceneResource(const ResourceFile& file,
                                       memory::Allocator* scratch_allocator,
                                       memory::Allocator* payload_allocator,
                                       SceneResource& resource);

inline bool UnpackSceneResource(const ResourceFile& file,
                                memory::Allocator* allocator,
                                SceneResource& resource) {
  return UnpackSceneResource(file, allocator, allocator, resource);
}
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_SCENE_SCENE_RESOURCE_H_
