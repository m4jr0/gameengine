// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SCENE_SCENE_INSTANCE_H_
#define COMET_RUNTIME_SCENE_SCENE_INSTANCE_H_

#include "comet/core/container/map.h"
#include "comet/data/resource/scene/scene_resource.h"
#include "comet/runtime/camera/camera_handle.h"
#include "comet/runtime/entity/entity_changes_fence.h"
#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/light/light_handle.h"
#include "comet/runtime/memory/allocator/tagged_allocator.h"

namespace comet {
namespace scene {
enum class SceneInstanceState : u8 { Empty, Loading, Loaded, Unloading };

class SceneInstance {
 public:
  SceneInstance() = default;
  SceneInstance(const SceneInstance&) = delete;
  SceneInstance& operator=(const SceneInstance&) = delete;

  // Readiness only; the resource and its dependencies are checked by Instantiate.
  // Call scene operations from the serialized logic update.
  [[nodiscard]] bool CanInstantiate() const noexcept;
  [[nodiscard]] bool Instantiate(resource::SceneResourceId id);
  [[nodiscard]] bool Unload();
  void Update();
  void ResetForShutdown();

  [[nodiscard]] SceneInstanceState GetState() const noexcept { return state_; }
  [[nodiscard]] entity::EntityId GetEntity(SceneEntityId id) const;
  [[nodiscard]] camera::CameraHandle GetCamera(SceneEntityId id) const;
  [[nodiscard]] light::LightHandle GetLight(SceneEntityId id) const;

 private:
  enum class CleanupKind : u8 { None, Model, Mesh, Skeleton, SkinnedMesh };

  // Runtime objects owned by an authored entity, not an ECS component.
  struct EntityRecord {
    entity::EntityId id{entity::kInvalidEntityId};
    camera::CameraHandle camera{};
    light::LightHandle light{};
    CleanupKind cleanup{CleanupKind::None};
  };

  struct InstantiationData;

  bool CreateEntities(const resource::SceneResource& scene,
                      InstantiationData& data);
  void CreateLights(const resource::SceneResource& scene,
                    const Array<math::Mat4>& globals);
  void CreateCameras(const resource::SceneResource& scene,
                     const Array<math::Mat4>& globals);

  void DestroyEntities();
  void Clear();

  memory::TaggedSystemAllocator allocator_{memory::kEngineMemoryTagEntity};
  Array<EntityRecord> entities_{&allocator_};
  Map<SceneEntityId, entity::EntityId> entity_ids_{&allocator_};
  entity::EntityChangesFence fence_{};
  camera::CameraHandle main_camera_{};
  SceneInstanceState state_{SceneInstanceState::Empty};
  bool rollback_{false};
};
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SCENE_SCENE_INSTANCE_H_
