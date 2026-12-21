// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_ENTITY_FACTORY_HANDLER_ENTITY_MESH_HANDLER_H_
#define COMET_RUNTIME_ENTITY_FACTORY_HANDLER_ENTITY_MESH_HANDLER_H_

#include "comet/core/math/matrix.h"
#include "comet/data/resource/model/model_resource.h"
#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/entity/factory/handler/entity_handler.h"

namespace comet {
namespace entity {
// Standalone static or skinned geometry. No model root, imported nodes or model resource
// handle are attached to the entity. Call on the logic update.
class MeshHandler : public Handler {
 public:
  // Attach once to a live entity with a committed or queued transform.
  // Failure leaves the caller's entity intact.
  [[nodiscard]] bool AttachStatic(
      EntityId id, const resource::StaticMeshResource& mesh,
      resource::MaterialResourceId material_id) const;
  [[nodiscard]] bool AttachSkinned(
      EntityId id, const resource::SkinnedMeshResource& mesh,
      resource::MaterialResourceId material_id, EntityId skeleton_id) const;

  EntityId GenerateStatic(resource::StaticModelResourceId model_id,
                          u32 mesh_id,
                          EntityId parent_id = kInvalidEntityId,
                          EntityId hierarchy_root = kInvalidEntityId,
                          const math::Mat4& local = math::Mat4{1.0f},
                          const math::Mat4& global = math::Mat4{1.0f}) const;

  // The caller already owns a loaded resource reference (e.g. scene loading).
  EntityId GenerateStatic(const resource::StaticMeshResource& mesh,
                          resource::MaterialResourceId material_id,
                          EntityId parent_id, EntityId hierarchy_root,
                          const math::Mat4& local,
                          const math::Mat4& global) const;

  EntityId GenerateSkinned(const resource::SkinnedMeshResource& mesh,
                           resource::MaterialResourceId material_id,
                           EntityId skeleton_id, EntityId parent_id,
                           EntityId hierarchy_root, const math::Mat4& local,
                           const math::Mat4& global) const;
  void DestroySkinned(EntityId entity_id) const;
  void DestroySkinnedImmediate(EntityId entity_id) const;
  void DestroyStatic(EntityId entity_id) const;
  // Only for committed entities; caller destroys authored children first.
  void DestroyStaticImmediate(EntityId entity_id) const;
};
}  // namespace entity
}  // namespace comet

#endif  // COMET_RUNTIME_ENTITY_FACTORY_HANDLER_ENTITY_MESH_HANDLER_H_
