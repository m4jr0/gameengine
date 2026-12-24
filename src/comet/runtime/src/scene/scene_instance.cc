// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet_runtime_pch.h"

#include "comet/runtime/scene/scene_instance.h"

#include "comet/core/memory/allocator/default_allocator.h"
#include "comet/core/memory/allocator/scratch_allocator.h"
#include "comet/runtime/continuation/continuation_manager.h"
#include "comet/runtime/entity/factory/entity_factory_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/resource/resource_manager.h"
#include "comet/runtime/scene/scene_component_registry.h"
#include "scene_handlers.generated.h"

namespace comet {
namespace scene {
namespace internal {
class PreparedSceneComponents {
 public:
  explicit PreparedSceneComponents(memory::Allocator& scratch)
      : tables_{&scratch} {}
  PreparedSceneComponents(const PreparedSceneComponents&) = delete;
  ~PreparedSceneComponents() {
    for (auto& table : tables_)
      if (table.values) table.release(table.values, *tables_.GetAllocator());
  }

  bool Prepare(
      const resource::SceneResource& scene,
      const SceneComponentRegistry* registry) {
    if (scene.components.IsEmpty()) return true;
    if (!registry) return false;
    tables_.Reserve(scene.components.GetSize());
    // Charge all game tables against one load budget, including nested values.
    resource::internal::PrismReadLimits limits{};
    for (const auto& source : scene.components) {
      const auto* entry{registry->Find(resource::GetComponentName(source))};
      if (!entry) return false;
      auto& table{tables_.EmplaceLast()};
      table.source = &source;
      serialization::BinaryReader reader{
          source.data.GetData(), source.data.GetSize(), tables_.GetAllocator(),
          limits.storage, limits.elements};
      if (!entry->prepare(table, scene, reader)) return false;
      limits.storage = reader.GetRemainingStorage();
      limits.elements = reader.GetRemainingElements();
    }
    return true;
  }

  bool Attach(const InstantiationContext& context) const {
    for (const auto& table : tables_)
      if (!table.attach(table, context.scene, context.entities)) return false;
    return true;
  }

 private:
  Array<PreparedTable> tables_{};
};
}  // namespace internal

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
    : entities_{&persistent}, entity_ids_{&persistent} {}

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
  internal::InstantiationContext context{
      *scene,
      entities_,
      Array<entity::EntityId>{&scratch},
      Array<math::Mat4>{&scratch},
      main_camera_,
      packet->time + packet->lag};
  internal::PreparedSceneComponents game_components{scratch};
  if (!game_components.Prepare(*scene, registry)) return false;
  internal::SceneComponentHandlers handlers{scratch};
  if (!handlers.Prepare(context)) return false;

  ReserveEntities(*scene);
  // Even a partial attachment must pass the fence before rollback.
  rollback_ = !handlers.Attach(context) || !game_components.Attach(context);
  fence_.Begin();
  state_ = SceneInstanceState::Loading;
  return !rollback_;
}

void SceneInstance::ReserveEntities(const resource::SceneResource& scene) {
  auto& manager{entity::EntityManager::Get()};
  const auto count{scene.entities.GetSize()};
  entities_.Reserve(count);
  if (count) entity_ids_.Reserve(count);

  // Every ID participates in rollback, including forward references.
  for (const auto& entry : scene.entities) {
    const auto id{manager.Generate()};
    entities_.PushLast(id);
    entity_ids_.Set(entry.id, id);
  }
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

entity::EntityId SceneInstance::GetEntity(SceneEntityId id) const {
  if (state_ != SceneInstanceState::Loaded) return entity::kInvalidEntityId;
  const auto* runtime_id{entity_ids_.TryGet(id)};
  if (!runtime_id || !entity::EntityManager::Get().IsEntity(*runtime_id))
    return entity::kInvalidEntityId;
  return *runtime_id;
}

void SceneInstance::DestroyEntities() {
  auto& manager{entity::EntityManager::Get()};
  // The ECS retires owned components at the same flush as their entities.
  for (usize i{entities_.GetSize()}; i > 0; --i) {
    const auto id{entities_[i - 1]};
    if (manager.IsEntity(id)) manager.Destroy(id);
  }
  fence_.Begin();
  state_ = SceneInstanceState::Unloading;
}

void SceneInstance::Clear() {
  main_camera_.Invalidate();
  // Drop all capacity before the owning arena can be rewound.
  entities_ = Array<entity::EntityId>{entities_.GetAllocator()};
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
