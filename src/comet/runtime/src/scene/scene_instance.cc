// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet/runtime/scene/scene_instance.h"

#include <memory>
#include <new>

#include "comet/runtime/memory/allocator/tagged_allocator.h"
#include "comet/runtime/continuation/continuation_manager.h"
#include "comet/runtime/entity/factory/entity_factory_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/resource/resource_manager.h"
#include "comet_runtime_pch.h"
#include "scene_component_handlers.h"

namespace comet {
namespace scene {
namespace {
memory::Allocator& GetSceneStorage() {
  static memory::TaggedSystemAllocator storage{memory::kEngineMemoryTagEntity};
  return storage;
}

// One load owns all pages. No frame reset or thread-local state is involved.
// Large arrays get their own page without increasing subsequent page sizes.
class InstantiationArena final : public memory::Allocator {
 public:
  InstantiationArena() = default;
  InstantiationArena(const InstantiationArena&) = delete;
  InstantiationArena& operator=(const InstantiationArena&) = delete;

  ~InstantiationArena() override {
    while (pages_) {
      auto* page{pages_};
      pages_ = page->next;
      backing_.Deallocate(page);
    }
  }

  void* AllocateAligned(usize size, memory::Alignment alignment) override {
    if (available_ >= size && cursor_) {
      if (auto* ptr{std::align(alignment, size, cursor_, available_)}) {
        cursor_ = static_cast<u8*>(ptr) + size;
        available_ -= size;
        return ptr;
      }
    }

    constexpr usize kPageSize{16 * 1024};
    const usize padding{static_cast<usize>(alignment) - 1};
    if (size > static_cast<usize>(-1) - sizeof(Page) - padding - alignof(Page))
      throw std::bad_alloc{};
    const auto required{size + padding};
    const auto capacity{required > kPageSize ? required : kPageSize};
    auto* storage{backing_.AllocateAligned(sizeof(Page) + capacity,
                                           alignof(Page))};
    pages_ = new (storage) Page{pages_};
    void* start{pages_ + 1};
    auto remaining{capacity};
    auto* ptr{std::align(alignment, size, start, remaining)};
    if (capacity == kPageSize) {
      cursor_ = static_cast<u8*>(ptr) + size;
      available_ = remaining - size;
    }
    return ptr;
  }

  void Deallocate(void*) override {}

 private:
  struct Page {
    Page* next;
  };

  memory::TaggedSystemAllocator backing_{memory::kEngineMemoryTagResourceScene};
  Page* pages_{nullptr};
  void* cursor_{nullptr};
  usize available_{0};
};

bool HasLogicFrame() noexcept {
  const auto& frame_manager{frame::FrameManager::Get()};
  return frame_manager.IsRunning() &&
         frame_manager.GetLogicFramePacket() != nullptr;
}

bool CanMutateScene() noexcept {
  return HasLogicFrame() && resource::ResourceManager::Get().IsRunning() &&
         entity::EntityManager::Get().IsRunning() &&
         entity::EntityFactoryManager::Get().IsRunning() &&
         geometry::GeometryManager::Get().IsRunning() &&
         ContinuationManager::Get().IsRunning();
}

struct SceneLease {
  resource::SceneResourceHandler::LoadedHandle handle;
  ~SceneLease() { resource::ResourceManager::Get().GetScenes()->Unload(handle); }
};
}  // namespace

SceneInstance::SceneInstance() : SceneInstance{GetSceneStorage()} {}

SceneInstance::SceneInstance(memory::Allocator& persistent)
    : entities_{&persistent}, entity_ids_{&persistent} {}

bool SceneInstance::CanInstantiate() const noexcept {
  return state_ == SceneInstanceState::Empty && CanMutateScene();
}

bool SceneInstance::Instantiate(resource::SceneResourceId id) {
  if (!id || !CanInstantiate()) return false;

  auto* scenes{resource::ResourceManager::Get().GetScenes()};
  const auto handle{scenes->Load(id)};
  if (!handle) return false;

  const SceneLease lease{handle};
  const auto* scene{scenes->Get(lease.handle)};
  if (!scene) return false;

  InstantiationArena arena{};
  const auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
  internal::InstantiationContext context{
      *scene, entities_, Array<entity::EntityId>{&arena},
      Array<math::Mat4>{&arena}, main_camera_, packet->time + packet->lag};
  internal::SceneComponentHandlers handlers{arena};
  if (!handlers.Prepare(context)) return false;

  ReserveEntities(*scene);
  // Even a partial attachment must pass the fence before rollback.
  rollback_ = !handlers.Attach(context);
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
  const auto* entity{entity_ids_.TryGet(id)};
  if (!entity || !entity::EntityManager::Get().IsEntity(*entity))
    return entity::kInvalidEntityId;
  return *entity;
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
  entities_ = Array<entity::EntityId>{entities_.GetAllocator()};
  entity_ids_ = Map<SceneEntityId, entity::EntityId>{entity_ids_.GetAllocator()};
}
}  // namespace scene
}  // namespace comet
