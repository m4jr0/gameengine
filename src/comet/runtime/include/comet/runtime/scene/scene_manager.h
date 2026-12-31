// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SCENE_SCENE_MANAGER_H_
#define COMET_RUNTIME_SCENE_SCENE_MANAGER_H_

#include "comet/core/essentials.h"
#include "comet/core/memory/allocator/default_allocator.h"
#include "comet/runtime/manager.h"
#include "comet/runtime/scene/scene_component_registry.h"
#include "comet/runtime/scene/scene_instance.h"
#include "comet/runtime/scene/scene_memory_context.h"

namespace comet {
namespace scene {
class SceneManager : public Manager {
 public:
  static SceneManager& Get();

  SceneManager() = default;
  SceneManager(const SceneManager&) = delete;
  SceneManager(SceneManager&&) = delete;
  SceneManager& operator=(const SceneManager&) = delete;
  SceneManager& operator=(SceneManager&&) = delete;
  ~SceneManager() override = default;

  void Update();

  // Register game types during startup, before requesting a scene.
  template <resource::PrismRecord T, typename Handler>
  [[nodiscard]] bool RegisterComponent() {
    return IsRunning() &&
           instance_.GetState() == SceneInstanceState::Empty &&
           components_.Register<T, Handler>();
  }

  // The budget is shared by all game component tables in one scene load.
  [[nodiscard]] bool SetComponentReadLimits(resource::PrismReadLimits limits) {
    if (!IsRunning() || instance_.GetState() != SceneInstanceState::Empty) {
      return false;
    }

    components_.SetReadLimits(limits);
    return true;
  }

  // Cooked scene lifecycle. Call from the serialized logic update.
  // Unload retires authored and spawned entities together. Generate directly
  // through EntityManager for world entities that outlive the scene.
  [[nodiscard]] entity::EntityId Spawn() { return instance_.Spawn(); }
  [[nodiscard]] bool Despawn(entity::EntityId id) {
    return instance_.Despawn(id);
  }

  [[nodiscard]] bool LoadSceneResource(CTStringView asset_path);
  [[nodiscard]] bool LoadSceneResource(resource::SceneResourceId id);
  [[nodiscard]] bool UnloadSceneResource();
  const SceneInstance& GetSceneInstance() const noexcept { return instance_; }

 protected:
  void OnInitialize() override;
  void OnShutdown() override;

 private:
  SceneComponentRegistry components_{memory::GetDefaultAllocator()};
  SceneMemoryContext memory_context_{};
  SceneInstance instance_{memory_context_.GetAllocator()};
};
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SCENE_SCENE_MANAGER_H_
