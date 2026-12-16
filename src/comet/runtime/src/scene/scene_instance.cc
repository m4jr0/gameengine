// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet_runtime_pch.h"

#include "comet/runtime/scene/scene_instance.h"

#include "comet/core/logger/logging.h"
#include "comet/core/math/geometry.h"
#include "comet/runtime/entity/factory/entity_factory_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/resource/resource_manager.h"

namespace comet {
namespace scene {
bool SceneInstance::Instantiate(resource::SceneResourceId id) {
  if (state_ != SceneInstanceState::Empty || !id ||
      !frame::FrameManager::Get().IsRunning() ||
      frame::FrameManager::Get().GetLogicFramePacket() == nullptr) return false;

  auto& resources{resource::ResourceManager::Get()};
  auto* scenes{resources.GetScenes()};
  const auto handle{scenes->Load(id)};
  if (!handle) return false;
  const auto* scene{scenes->Get(handle)};
  auto* models{resources.GetStaticModels()};

  // Hold a reference to every distinct dependency before touching the ECS.
  // This also avoids repeatedly loading shared models from disk.
  using ModelHandle = resource::StaticModelResourceHandler::LoadedHandle;
  Map<resource::StaticModelResourceId, ModelHandle> dependencies{&allocator_};
  Array<ModelHandle> retained{&allocator_};
  struct MeshSource {
    const resource::StaticMeshResource* mesh{nullptr};
    resource::MaterialResourceId material_id{};
  };
  Array<MeshSource> mesh_sources{&allocator_};
  bool valid{scene != nullptr};
  if (valid) {
    mesh_sources.Resize(scene->entities.GetSize());
    for (usize i{0}; i < scene->entities.GetSize(); ++i) {
      const auto& entry{scene->entities[i]};
      const auto model_id{entry.static_model_id ? entry.static_model_id :
                                                    entry.mesh_model_id};
      if (!model_id) continue;
      const auto* dependency{dependencies.TryGet(model_id)};
      if (dependency == nullptr) {
        const auto loaded{models->Load(model_id)};
        if (!loaded) {
          valid = false;
          break;
        }
        dependencies.Set(model_id, loaded);
        retained.PushLast(loaded);
        dependency = dependencies.TryGet(model_id);
      }
      if (entry.mesh_model_id) {
        const auto* model{models->Get(*dependency)};
        auto& source{mesh_sources[i]};
        if (model == nullptr ||
            (source.mesh = resource::TryResolveStaticMesh(
                *model, entry.mesh_id, source.material_id)) == nullptr) {
          COMET_LOG_ERROR(LoggerType::Core, "SceneInstance::Instantiate",
                          "invalid scene mesh subasset", "model_id", model_id,
                          "mesh_id", entry.mesh_id);
          valid = false;
          break;
        }
      }
    }
  }

  if (valid) {
    auto& manager{entity::EntityManager::Get()};
    auto& physics{physics::PhysicsManager::Get()};
    const auto& factories{entity::EntityFactoryManager::Get()};
    const auto* factory{factories.GetModel()};
    const auto* mesh_factory{factories.GetMesh()};
    Array<entity::EntityId> roots{&allocator_};
    Array<math::Mat4> globals{&allocator_};
    entities_.Reserve(scene->entities.GetSize());
    if (!scene->entities.IsEmpty()) entity_ids_.Reserve(scene->entities.GetSize());
    roots.Reserve(scene->entities.GetSize());
    globals.Reserve(scene->entities.GetSize());
    for (usize i{0}; i < scene->entities.GetSize(); ++i) {
      const auto& entry{scene->entities[i]};
      const auto local{math::ComposeTransform(entry.transform.position,
                                              entry.transform.rotation,
                                              entry.transform.scale)};
      const bool is_root{entry.parent_index == resource::kSceneRootIndex};
      const auto parent{is_root ? entity::kInvalidEntityId
                                : entities_[entry.parent_index].id};
      auto root{is_root ? entity::kInvalidEntityId : roots[entry.parent_index]};
      const auto global{is_root ? local : globals[entry.parent_index] * local};
      auto kind{GeometryKind::None};
      entity::EntityId runtime_id{entity::kInvalidEntityId};
      if (entry.static_model_id) {
        kind = GeometryKind::Model;
        runtime_id = factory->GenerateStatic(entry.static_model_id,
            resource::ResourceLifeSpan::Manual, parent, root, local, global);
      } else if (entry.mesh_model_id) {
        kind = GeometryKind::Mesh;
        const auto& source{mesh_sources[i]};
        runtime_id = mesh_factory->GenerateStatic(*source.mesh, source.material_id,
                                                   parent, root, local, global);
      } else {
        runtime_id = manager.Generate();
        if (is_root) {
          manager.AddComponents(runtime_id,
              physics.GenerateTransformComponent(runtime_id, parent, local, global),
              physics.GenerateTransformRootComponent());
        } else {
          manager.AddChildComponents(runtime_id, parent,
              physics.GenerateTransformComponent(root, parent, local, global));
        }
      }
      if (runtime_id == entity::kInvalidEntityId) {
        valid = false;
        break;
      }
      if (is_root) root = runtime_id;
      entities_.PushLast(Entity{runtime_id, kind});
      entity_ids_.Set(entry.id, runtime_id);
      roots.PushLast(root);
      globals.PushLast(global);
    }
    // Factory geometry registration runs after the entity changes fence.
    rollback_ = !valid;
    fence_.Begin();
    state_ = SceneInstanceState::Loading;
  }

  for (const auto dependency : retained) models->Unload(dependency);
  scenes->Unload(handle);
  return valid;
}

bool SceneInstance::Unload() {
  if (state_ != SceneInstanceState::Loaded ||
      !frame::FrameManager::Get().IsRunning() ||
      frame::FrameManager::Get().GetLogicFramePacket() == nullptr) return false;
  DestroyEntities();
  return true;
}

void SceneInstance::Update() {
  if (state_ == SceneInstanceState::Loading && fence_.Poll()) {
    state_ = SceneInstanceState::Loaded;
    if (rollback_) DestroyEntities();
  } else if (state_ == SceneInstanceState::Unloading && fence_.Poll()) {
    Clear();
  }
}

entity::EntityId SceneInstance::GetEntity(SceneEntityId id) const {
  if (state_ != SceneInstanceState::Loaded) return entity::kInvalidEntityId;
  const auto* entity{entity_ids_.TryGet(id)};
  return entity == nullptr ? entity::kInvalidEntityId : *entity;
}

void SceneInstance::DestroyEntities() {
  auto& manager{entity::EntityManager::Get()};
  const auto& factories{entity::EntityFactoryManager::Get()};
  // Children before parents, including model-owned generated mesh children.
  for (usize i{entities_.GetSize()}; i > 0; --i) {
    const auto& entry{entities_[i - 1]};
    if (!manager.IsEntity(entry.id)) continue;
    if (entry.geometry == GeometryKind::Model)
      factories.GetModel()->DestroyStaticImmediate(entry.id);
    else if (entry.geometry == GeometryKind::Mesh)
      factories.GetMesh()->DestroyStaticImmediate(entry.id);
    else manager.Destroy(entry.id);
  }
  fence_.Begin();
  state_ = SceneInstanceState::Unloading;
}

void SceneInstance::Clear() {
  entities_.Clear();
  entity_ids_.Clear();
  fence_.Reset();
  rollback_ = false;
  state_ = SceneInstanceState::Empty;
}

void SceneInstance::ResetForShutdown() {
  // Engine shutdown owns teardown of all ECS, geometry and resource pools.
  // No logic packet is guaranteed once the frame loop has stopped.
  Clear();
  entities_ = Array<Entity>{&allocator_};
  entity_ids_ = Map<SceneEntityId, entity::EntityId>{&allocator_};
}
}  // namespace scene
}  // namespace comet
