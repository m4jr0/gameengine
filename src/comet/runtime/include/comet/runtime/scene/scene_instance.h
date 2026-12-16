// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SCENE_SCENE_INSTANCE_H_
#define COMET_RUNTIME_SCENE_SCENE_INSTANCE_H_

#include "comet/core/container/map.h"
#include "comet/data/resource/scene/scene_resource.h"
#include "comet/runtime/entity/entity_changes_fence.h"
#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/camera/camera_handle.h"
#include "comet/runtime/light/light_handle.h"
#include "comet/runtime/memory/allocator/tagged_allocator.h"

namespace comet {
namespace scene {
enum class SceneInstanceState : u8 { Empty, Loading, Loaded, Unloading };

// Owned by the scene manager. All operations run on the serialized logic
// update, with a logic frame packet available. No global scene events are used.
class SceneInstance {
 public:
  SceneInstance() = default;
  SceneInstance(const SceneInstance&) = delete;
  SceneInstance& operator=(const SceneInstance&) = delete;

  [[nodiscard]] bool Instantiate(resource::SceneResourceId id);
  [[nodiscard]] bool Unload();
  void Update();
  void ResetForShutdown();

  SceneInstanceState GetState() const noexcept { return state_; }
  entity::EntityId GetEntity(SceneEntityId id) const;
  camera::CameraHandle GetCamera(SceneEntityId id) const;
  light::LightHandle GetLight(SceneEntityId id) const;

 private:
  enum class GeometryKind : u8 { None, Model, Mesh, Skeleton, SkinnedMesh };

  struct Entity {
    entity::EntityId id{entity::kInvalidEntityId};
    GeometryKind geometry{GeometryKind::None};
    camera::CameraHandle camera{};
    light::LightHandle light{};
  };

  void DestroyEntities();
  void Clear();

  memory::TaggedSystemAllocator allocator_{memory::kEngineMemoryTagEntity};
  Array<Entity> entities_{&allocator_};
  Map<SceneEntityId, entity::EntityId> entity_ids_{&allocator_};
  entity::EntityChangesFence fence_{};
  SceneInstanceState state_{SceneInstanceState::Empty};
  bool rollback_{false};
  camera::CameraHandle main_camera_{};
};
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SCENE_SCENE_INSTANCE_H_
