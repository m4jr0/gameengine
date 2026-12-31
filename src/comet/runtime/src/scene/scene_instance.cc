// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/scene/scene_instance.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/default_allocator.h"
#include "comet/core/memory/allocator/scratch_allocator.h"
#include "comet/runtime/continuation/continuation_manager.h"
#include "comet/runtime/entity/factory/entity_factory_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/resource/resource_manager.h"
#include "scene_handlers.generated.h"

namespace comet {
namespace scene {
namespace {
bool HasLogicFrame() noexcept {
  const auto& frame_manager{frame::FrameManager::Get()};
  return frame_manager.IsRunning() &&
         frame_manager.GetLogicFramePacket() != nullptr;
}

bool CanMutateScene() noexcept {
  return HasLogicFrame() &&
         resource::ResourceManager::Get().IsRunning() &&
         entity::EntityManager::Get().IsRunning() &&
         entity::EntityFactoryManager::Get().IsRunning() &&
         geometry::GeometryManager::Get().IsRunning() &&
         ContinuationManager::Get().IsRunning();
}

struct SceneLease {
  resource::SceneResourceHandler::LoadedHandle handle;
  ~SceneLease() {
    resource::ResourceManager::Get().GetScenes()->Unload(handle);
  }
};
}  // namespace

SceneInstance::SceneInstance() : SceneInstance{memory::GetDefaultAllocator()} {}

SceneInstance::SceneInstance(memory::Allocator& persistent)
    : entity_ids_{&persistent} {}

bool SceneInstance::CanInstantiate() const noexcept {
  return state_ == SceneInstanceState::Empty && CanMutateScene();
}

bool SceneInstance::Instantiate(
    resource::SceneResourceId id, const SceneComponentRegistry* registry) {
  if (!id || !CanInstantiate()) return false;

  auto* scenes{resource::ResourceManager::Get().GetScenes()};
  const auto handle{scenes->Load(id)};
  if (!handle) return false;

  const SceneLease lease{handle};
  const auto* scene{scenes->Get(lease.handle)};
  if (!scene) return false;

  // The logic job completes before frame scratch resets. Only IDs and
  // transferred component values may survive this synchronous load.
  auto& scratch{memory::GetScratchAllocator()};
  const auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
  Array<entity::EntityId> entities{&scratch};
  internal::InstantiationContext context{
      *scene,
      entities,
      Array<entity::EntityId>{&scratch},
      Array<math::Mat4>{&scratch},
      main_camera_,
      packet->time + packet->lag};
  internal::SceneComponentHandlers handlers{scratch};
  if (!handlers.Prepare(context, registry)) return false;

  ReserveEntities(*scene, entities);
  // Even a partial attachment must pass the fence before rollback.
  rollback_ = !handlers.Attach(context);
  fence_.Begin();
  state_ = SceneInstanceState::Loading;
  return !rollback_;
}

void SceneInstance::ReserveEntities(const resource::SceneResource& scene,
                                    Array<entity::EntityId>& entities) {
  auto& manager{entity::EntityManager::Get()};
  const auto count{scene.entities.GetSize()};
  scope_ = manager.OpenScope(count);
  entities.Reserve(count);
  if (count) entity_ids_.Reserve(count);

  // Every ID participates in rollback, including forward references.
  for (const auto& entry : scene.entities) {
    const auto id{manager.Generate(scope_)};
    entities.PushLast(id);
    entity_ids_.Set(entry.id, id);
  }
}

entity::EntityId SceneInstance::Spawn() {
  if (state_ != SceneInstanceState::Loaded || !CanMutateScene()) {
    return entity::kInvalidEntityId;
  }
  return entity::EntityManager::Get().Generate(scope_);
}

bool SceneInstance::Despawn(entity::EntityId id) {
  if (!CanMutateScene() || !Owns(id)) return false;
  entity::EntityManager::Get().Destroy(id);
  return true;
}

bool SceneInstance::Unload() {
  if (state_ != SceneInstanceState::Loaded || !CanMutateScene()) return false;
  DestroyEntities();
  return true;
}

void SceneInstance::Update() {
  if (state_ == SceneInstanceState::Loading && fence_.Poll()) {
    state_ = SceneInstanceState::Loaded;
    if (rollback_)
      DestroyEntities();
    else
      internal::CameraHandler::Activate(main_camera_);
  } else if (state_ == SceneInstanceState::Unloading && fence_.Poll()) {
    Clear();
  }
}

bool SceneInstance::Owns(entity::EntityId id) const {
  return state_ == SceneInstanceState::Loaded &&
         entity::EntityManager::Get().Owns(scope_, id);
}

entity::EntityId SceneInstance::GetEntity(SceneEntityId id) const {
  if (state_ != SceneInstanceState::Loaded) return entity::kInvalidEntityId;
  const auto* runtime_id{entity_ids_.TryGet(id)};
  if (!runtime_id || !Owns(*runtime_id))
    return entity::kInvalidEntityId;
  return *runtime_id;
}

void SceneInstance::DestroyEntities() {
  [[maybe_unused]] const bool closed{
      entity::EntityManager::Get().CloseScope(scope_)};
  COMET_ASSERT(closed, "SceneInstance::DestroyEntities", "invalid scene scope");
  fence_.Begin();
  state_ = SceneInstanceState::Unloading;
}

void SceneInstance::Clear() {
  main_camera_.Invalidate();
  // Drop all capacity before the owning arena can be rewound.
  scope_ = {};
  entity_ids_ =
      Map<SceneEntityId, entity::EntityId>{entity_ids_.GetAllocator()};
  fence_.Reset();
  rollback_ = false;
  state_ = SceneInstanceState::Empty;
}

void SceneInstance::ResetForShutdown() {
  // Engine shutdown owns teardown of all ECS, geometry and resource pools.
  // No logic packet is guaranteed once the frame loop has stopped.
  Clear();
}
}  // namespace scene
}  // namespace comet
