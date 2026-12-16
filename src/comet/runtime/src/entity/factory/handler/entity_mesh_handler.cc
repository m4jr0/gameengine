// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet_runtime_pch.h"

#include "comet/runtime/entity/factory/handler/entity_mesh_handler.h"

#include "comet/runtime/entity/entity_changes_fence.h"
#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/geometry/geometry_manager.h"
#include "comet/runtime/physics/physics_manager.h"
#include "comet/runtime/profiler/profiler.h"
#include "comet/runtime/resource/resource_manager.h"

namespace comet {
namespace entity {
EntityId MeshHandler::GenerateStatic(resource::StaticModelResourceId model_id,
                                     u32 mesh_id, EntityId parent_id,
                                     EntityId hierarchy_root,
                                     const math::Mat4& local,
                                     const math::Mat4& global) const {
  if (!model_id || mesh_id == 0 || mesh_id == kU32Max ||
      !frame::FrameManager::Get().IsRunning() ||
      frame::FrameManager::Get().GetLogicFramePacket() == nullptr) {
    return kInvalidEntityId;
  }
  auto* models{resource::ResourceManager::Get().GetStaticModels()};
  const auto handle{models->Load(model_id)};
  if (!handle) return kInvalidEntityId;
  const auto* model{models->Get(handle)};
  resource::MaterialResourceId material_id{};
  const auto* mesh{model == nullptr ? nullptr :
      resource::TryResolveStaticMesh(*model, mesh_id, material_id)};
  const auto entity_id{mesh == nullptr ? kInvalidEntityId :
      GenerateStatic(*mesh, material_id, parent_id, hierarchy_root, local,
                     global)};
  // GeometryManager owns a copy of the geometry while any instance uses it.
  models->Unload(handle);
  return entity_id;
}

EntityId MeshHandler::GenerateStatic(
    const resource::StaticMeshResource& mesh,
    resource::MaterialResourceId material_id, EntityId parent_id,
    EntityId hierarchy_root, const math::Mat4& local,
    const math::Mat4& global) const {
  COMET_PROFILE("MeshHandler::GenerateStatic");
  if (mesh.type != geometry::MeshType::Static ||
      mesh.resource_id == resource::kInvalidRawResourceId ||
      mesh.internal_id == 0 ||
      mesh.internal_id == resource::kInvalidRawResourceId ||
      !frame::FrameManager::Get().IsRunning() ||
      frame::FrameManager::Get().GetLogicFramePacket() == nullptr ||
      (parent_id != kInvalidEntityId && hierarchy_root == kInvalidEntityId)) {
    return kInvalidEntityId;
  }

  auto& manager{EntityManager::Get()};
  auto& geometry_manager{geometry::GeometryManager::Get()};
  auto& physics{physics::PhysicsManager::Get()};
  const auto id{manager.Generate()};
  // A standalone mesh is its own render grouping owner. It must not be
  // registered as a child of an unrelated skeletal or static model.
  auto mesh_cmp{
      geometry_manager.GenerateStaticMeshComponent(mesh, id, id, material_id)};
  if (!mesh_cmp.mesh_handle) {
    manager.Destroy(id);
    return kInvalidEntityId;
  }

  if (parent_id == kInvalidEntityId) {
    manager.AddComponents(id, mesh_cmp,
        physics.GenerateTransformComponent(id, parent_id, local, global),
        physics.GenerateTransformRootComponent());
  } else {
    manager.AddChildComponents(id, parent_id, mesh_cmp,
        physics.GenerateTransformComponent(hierarchy_root, parent_id, local,
                                           global));
  }
  AfterEntityChanges([id] {
    auto& manager{EntityManager::Get()};
    if (!manager.IsEntity(id)) return;
    const auto* mesh{manager.GetComponent<geometry::MeshComponent>(id)};
    const auto* transform{
        manager.GetComponent<transform::TransformComponent>(id)};
    auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
    COMET_ASSERT(mesh != nullptr && transform != nullptr && packet != nullptr,
                 "MeshHandler::GenerateStatic", "missing geometry or packet");
    packet->RegisterNewGeometry(id, mesh, transform);
  });
  return id;
}

EntityId MeshHandler::GenerateSkinned(
    const resource::SkinnedMeshResource& mesh,
    resource::MaterialResourceId material_id, EntityId skeleton_id,
    EntityId parent_id,
    EntityId hierarchy_root, const math::Mat4& local,
    const math::Mat4& global) const {
  COMET_PROFILE("MeshHandler::GenerateSkinned");
  if (!EntityManager::Get().IsEntity(skeleton_id) ||
      mesh.type != geometry::MeshType::Skinned ||
      mesh.resource_id == resource::kInvalidRawResourceId ||
      mesh.internal_id == 0 ||
      mesh.internal_id == resource::kInvalidRawResourceId ||
      !frame::FrameManager::Get().IsRunning() ||
      frame::FrameManager::Get().GetLogicFramePacket() == nullptr ||
      (parent_id != kInvalidEntityId && hierarchy_root == kInvalidEntityId)) {
    return kInvalidEntityId;
  }

  auto& manager{EntityManager::Get()};
  auto& geometry_manager{geometry::GeometryManager::Get()};
  auto& physics{physics::PhysicsManager::Get()};
  const auto id{manager.Generate()};
  // The skeleton owner is independent of the authored transform parent.
  auto mesh_cmp{
      geometry_manager.GenerateSkinnedMeshComponent(
          mesh, id, skeleton_id, material_id)};
  if (!mesh_cmp.mesh_handle) {
    manager.Destroy(id);
    return kInvalidEntityId;
  }

  if (parent_id == kInvalidEntityId) {
    manager.AddComponents(id, mesh_cmp,
        physics.GenerateTransformComponent(id, parent_id, local, global),
        physics.GenerateTransformRootComponent());
  } else {
    manager.AddChildComponents(id, parent_id, mesh_cmp,
        physics.GenerateTransformComponent(hierarchy_root, parent_id, local,
                                           global));
  }
  AfterEntityChanges([id] {
    auto& manager{EntityManager::Get()};
    if (!manager.IsEntity(id)) return;
    const auto* mesh{manager.GetComponent<geometry::MeshComponent>(id)};
    const auto* transform{
        manager.GetComponent<transform::TransformComponent>(id)};
    auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
    COMET_ASSERT(mesh != nullptr && transform != nullptr && packet != nullptr,
                 "MeshHandler::GenerateSkinned", "missing geometry or packet");
    packet->RegisterNewGeometry(id, mesh, transform);
  });
  return id;
}

void MeshHandler::DestroyStatic(EntityId entity_id) const {
  AfterEntityChanges([this, entity_id] { DestroyStaticImmediate(entity_id); });
}

void MeshHandler::DestroyStaticImmediate(EntityId entity_id) const {
  COMET_PROFILE("MeshHandler::DestroyStaticImmediate");
  auto& manager{EntityManager::Get()};
  if (!manager.IsEntity(entity_id)) return;
  auto* mesh{manager.GetComponent<geometry::MeshComponent>(entity_id)};
  if (mesh == nullptr || mesh->model_entity_id != entity_id) return;

  auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
  COMET_ASSERT(packet != nullptr, "MeshHandler::DestroyStaticImmediate",
               "missing logic packet");
  if (packet == nullptr) return;
  if (mesh->mesh_handle) {
    packet->RegisterRemovedGeometry(entity_id, entity_id, mesh->mesh_handle);
  }
  geometry::GeometryManager::Get().DestroyStaticMeshComponent(mesh);
  auto& physics{physics::PhysicsManager::Get()};
  auto* transform{manager.GetComponent<transform::TransformComponent>(entity_id)};
  if (transform != nullptr) physics.DestroyTransformComponent(transform);
  auto* root{manager.GetComponent<transform::TransformRootComponent>(entity_id)};
  if (root != nullptr) physics.DestroyTransformRootComponent(root);
  manager.Destroy(entity_id);
}

void MeshHandler::DestroySkinned(EntityId entity_id) const {
  AfterEntityChanges([this, entity_id] { DestroySkinnedImmediate(entity_id); });
}

void MeshHandler::DestroySkinnedImmediate(EntityId entity_id) const {
  COMET_PROFILE("MeshHandler::DestroySkinnedImmediate");
  auto& manager{EntityManager::Get()};
  if (!manager.IsEntity(entity_id)) return;
  auto* mesh{manager.GetComponent<geometry::MeshComponent>(entity_id)};
  if (mesh == nullptr || mesh->model_entity_id == entity_id ||
      manager.GetComponent<geometry::ModelMeshReferenceComponent>(entity_id) !=
          nullptr) return;

  auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
  COMET_ASSERT(packet != nullptr, "MeshHandler::DestroySkinnedImmediate",
               "missing logic packet");
  if (packet == nullptr) return;
  if (mesh->mesh_handle) {
    packet->RegisterRemovedGeometry(entity_id, mesh->model_entity_id,
                                    mesh->mesh_handle);
  }
  geometry::GeometryManager::Get().DestroySkinnedMeshComponent(mesh);
  auto& physics{physics::PhysicsManager::Get()};
  auto* transform{manager.GetComponent<transform::TransformComponent>(entity_id)};
  if (transform != nullptr) physics.DestroyTransformComponent(transform);
  auto* root{manager.GetComponent<transform::TransformRootComponent>(entity_id)};
  if (root != nullptr) physics.DestroyTransformRootComponent(root);
  manager.Destroy(entity_id);
}
}  // namespace entity
}  // namespace comet
