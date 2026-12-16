// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet_runtime_pch.h"

#include "comet/runtime/scene/scene_instance.h"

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
  bool valid{scene != nullptr};
  if (valid) {
    for (const auto& entry : scene->entities) {
      if (!entry.static_model_id ||
          dependencies.TryGet(entry.static_model_id) != nullptr) continue;
      const auto dependency{models->Load(entry.static_model_id)};
      if (!dependency) {
        valid = false;
        break;
      }
      dependencies.Set(entry.static_model_id, dependency);
      retained.PushLast(dependency);
    }
  }

  if (valid) {
    auto& manager{entity::EntityManager::Get()};
    auto& physics{physics::PhysicsManager::Get()};
    const auto* factory{entity::EntityFactoryManager::Get().GetModel()};
    Array<entity::EntityId> roots{&allocator_};
    Array<math::Mat4> globals{&allocator_};
    entities_.Reserve(scene->entities.GetSize());
    if (!scene->entities.IsEmpty()) entity_ids_.Reserve(scene->entities.GetSize());
    roots.Reserve(scene->entities.GetSize());
    globals.Reserve(scene->entities.GetSize());
    for (const auto& entry : scene->entities) {
      const auto local{math::ComposeTransform(entry.transform.position,
                                              entry.transform.rotation,
                                              entry.transform.scale)};
      const bool is_root{entry.parent_index == resource::kSceneRootIndex};
      const auto parent{is_root ? entity::kInvalidEntityId
                                : entities_[entry.parent_index].id};
      auto root{is_root ? entity::kInvalidEntityId : roots[entry.parent_index]};
      const auto global{is_root ? local : local * globals[entry.parent_index]};
      const bool has_model{entry.static_model_id.IsValid()};
      entity::EntityId runtime_id{entity::kInvalidEntityId};
      if (has_model) {
        runtime_id = factory->GenerateStatic(entry.static_model_id,
            resource::ResourceLifeSpan::Manual, parent, root, local, global);
        if (runtime_id == entity::kInvalidEntityId) {
          valid = false;
          break;
        }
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
      if (is_root) root = runtime_id;
      entities_.PushLast(Entity{runtime_id, has_model});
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
  const auto* factory{entity::EntityFactoryManager::Get().GetModel()};
  // Children before parents, including model-owned generated mesh children.
  for (usize i{entities_.GetSize()}; i > 0; --i) {
    const auto& entry{entities_[i - 1]};
    if (!manager.IsEntity(entry.id)) continue;
    if (entry.has_model) factory->DestroyStaticImmediate(entry.id);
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
