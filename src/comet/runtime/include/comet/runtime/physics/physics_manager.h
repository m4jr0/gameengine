// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_PHYSICS_PHYSICS_MANAGER_H_
#define COMET_RUNTIME_PHYSICS_PHYSICS_MANAGER_H_

#include "comet/core/essentials.h"
#include "comet/core/math/matrix.h"
#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/frame/frame_packet.h"
#include "comet/runtime/manager.h"
#include "comet/runtime/transform/component/transform_component.h"

namespace comet {
namespace physics {
class PhysicsManager : public Manager {
 public:
  static PhysicsManager& Get();

  PhysicsManager() = default;
  PhysicsManager(const PhysicsManager&) = delete;
  PhysicsManager(PhysicsManager&&) = delete;
  PhysicsManager& operator=(const PhysicsManager&) = delete;
  PhysicsManager& operator=(PhysicsManager&&) = delete;
  ~PhysicsManager() override = default;

  void Update(frame::FramePacket* packet);

  transform::TransformRootComponent GenerateTransformRootComponent() const;
  transform::TransformComponent GenerateTransformComponent(
      entity::EntityId root_entity_id,
      entity::EntityId parent_entity_id = entity::kInvalidEntityId,
      math::Mat4 local = math::Mat4{1.0f},
      math::Mat4 global = math::Mat4{1.0f}) const;

  void DestroyTransformRootComponent(
      transform::TransformRootComponent* transform_root_cmp) const;
  void DestroyTransformComponent(
      transform::TransformComponent* transform_cmp) const;

  u32 GetFrameRate() const noexcept;
  f64 GetFrameTime() const noexcept;

 protected:
  void OnShutdown() override;

 private:
  void UpdateEntityTransforms(frame::FramePacket* packet);

  void UpdateTree(
      frame::FramePacket* packet, entity::EntityId root_entity_id,
      const transform::TransformComponent* root_transform_cmp) const;

  u32 counter_{0};
  u32 frame_rate_{0};
  f64 current_time_{.0};
  f64 last_current_time_{.0};
  f64 lag_{.0};
  frame::FramePacket* current_frame_packet_{nullptr};
};
}  // namespace physics
}  // namespace comet

#endif  // COMET_RUNTIME_PHYSICS_PHYSICS_MANAGER_H_
