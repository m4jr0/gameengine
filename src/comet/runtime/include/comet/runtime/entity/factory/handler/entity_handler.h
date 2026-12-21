// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_ENTITY_FACTORY_HANDLER_ENTITY_HANDLER_H_
#define COMET_RUNTIME_ENTITY_FACTORY_HANDLER_ENTITY_HANDLER_H_

#include "comet/core/essentials.h"

#include "comet/core/math/matrix.h"
#include "comet/runtime/entity/entity_id.h"

#include "comet/runtime/geometry/component/mesh_component.h"

namespace comet {
namespace entity {
// Queue the transform and hierarchy relationship in the same ECS batch.
void AttachTransform(EntityId id, EntityId parent, EntityId root,
                     const math::Mat4& local, const math::Mat4& global);

class Handler {
 public:
  Handler() = default;
  Handler(const Handler&) = delete;
  Handler(Handler&&) = delete;
  Handler& operator=(const Handler&) = delete;
  Handler& operator=(Handler&&) = delete;
  virtual ~Handler();

  void Initialize();
  void Shutdown();

  bool IsInitialized() const noexcept;

 protected:
  static bool AttachMesh(EntityId id, const geometry::MeshComponent& mesh);
  virtual void OnInitialize();
  virtual void OnShutdown();

 protected:
  bool is_initialized_{false};
};
}  // namespace entity
}  // namespace comet

#endif  // COMET_RUNTIME_ENTITY_FACTORY_HANDLER_ENTITY_HANDLER_H_
