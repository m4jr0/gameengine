// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/entity/factory/handler/entity_primitive_handler.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/geometry/component/mesh_component.h"
#include "comet/runtime/geometry/geometry_manager.h"
#include "comet/runtime/physics/physics_manager.h"

namespace comet {
namespace entity {
EntityId PrimitiveHandler::GenerateCube(f32 size,
                                        resource::ResourceLifeSpan) const {
  auto& manager{EntityManager::Get()};
  const auto id{manager.Generate()};
  AttachTransform(id, kInvalidEntityId, id, math::Mat4{1.0f}, math::Mat4{1.0f});
  if (AttachCube(id, size)) return id;
  manager.Destroy(id);
  return kInvalidEntityId;
}

bool PrimitiveHandler::AttachCube(EntityId id, f32 size) const {
  if (!EntityManager::Get().IsEntity(id)) return false;
  geometry::MeshComponent mesh{};
  mesh.entity_id = id;
  mesh.model_entity_id = id;
  mesh.mesh_handle = geometry::GeometryManager::Get().GenerateCube(size);
  mesh.material_resource_id = resource::GetDefaultMaterialId();
  return AttachMesh(id, mesh);
}
}  // namespace entity
}  // namespace comet
