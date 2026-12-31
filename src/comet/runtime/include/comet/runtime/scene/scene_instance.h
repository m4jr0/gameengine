// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SCENE_SCENE_INSTANCE_H_
#define COMET_RUNTIME_SCENE_SCENE_INSTANCE_H_

#include "comet/core/container/map.h"
#include "comet/core/memory/allocator/allocator.h"
#include "comet/data/resource/scene/scene_resource.h"
#include "comet/runtime/camera/camera_handle.h"
#include "comet/runtime/entity/entity_changes_fence.h"
#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/light/light_handle.h"

namespace comet {
namespace scene {
namespace internal {
class PreparedScene;
}  // namespace internal
class SceneComponentRegistry;

enum class SceneInstanceState : u8 { Empty, Loading, Loaded, Unloading };

class SceneInstance {
 public:
  SceneInstance();
  // Borrowed storage must outlive the instance, including shutdown reset.
  explicit SceneInstance(memory::Allocator& persistent);
  SceneInstance(const SceneInstance&) = delete;
  SceneInstance& operator=(const SceneInstance&) = delete;

  // Readiness only; the resource and its dependencies are checked by
  // Instantiate. Call scene operations from the serialized logic update.
  [[nodiscard]] bool CanInstantiate() const noexcept;
  [[nodiscard]] bool Instantiate(
      resource::SceneResourceId id,
      const SceneComponentRegistry* registry = nullptr);
  // Spawn reserves an empty ECS entity immediately. Add components through
  // EntityManager as usual. Runtime spawns never enter the authored ID map.
  [[nodiscard]] entity::EntityId Spawn();
  [[nodiscard]] bool Despawn(entity::EntityId id);
  [[nodiscard]] bool Unload();
  void Update();
  void ResetForShutdown();

  [[nodiscard]] SceneInstanceState GetState() const noexcept { return state_; }
  [[nodiscard]] bool Owns(entity::EntityId id) const;
  [[nodiscard]] entity::EntityId GetEntity(SceneEntityId id) const;
  [[nodiscard]] camera::CameraHandle GetCamera(SceneEntityId id) const;
  [[nodiscard]] light::LightHandle GetLight(SceneEntityId id) const;

 private:
  friend class SceneManager;
  [[nodiscard]] bool Publish(internal::PreparedScene& prepared);
  void ReserveEntities(const resource::SceneResource& scene,
                       Array<entity::EntityId>& entities);
  void DestroyEntities();
  void Clear();

  entity::EntityScopeId scope_{};
  Map<SceneEntityId, entity::EntityId> entity_ids_;
  entity::EntityChangesFence fence_{};
  camera::CameraHandle main_camera_{};
  SceneInstanceState state_{SceneInstanceState::Empty};
  bool rollback_{false};
};
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SCENE_SCENE_INSTANCE_H_
