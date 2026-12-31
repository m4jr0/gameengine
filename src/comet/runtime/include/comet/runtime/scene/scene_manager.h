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
namespace internal {
struct SceneLoadRequest;
}  // namespace internal

struct SceneLoadTicket {
  u64 generation{0};
  explicit operator bool() const noexcept { return generation != 0; }
};

enum class SceneLoadState : u8 {
  Invalid,
  Preparing,
  Publishing,
  Cancelling,
  Cancelled,
  Failed,
  Loaded
};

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
    return CanBeginLoad() && components_.Register<T, Handler>();
  }

  // The budget is shared by all game component tables in one scene load.
  [[nodiscard]] bool SetComponentReadLimits(resource::PrismReadLimits limits) {
    if (!CanBeginLoad()) return false;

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

  // One request at a time. Poll and cancel on the logic fiber. Decode,
  // validation, dependency collection and preparation must be worker-safe.
  // Attach runs during Update. Cancellation drains outstanding reads and
  // rolls back any pending attachment before reporting Cancelled.
  [[nodiscard]] SceneLoadTicket LoadSceneAsync(resource::SceneResourceId id);
  [[nodiscard]] SceneLoadTicket LoadSceneAsync(CTStringView asset_path);
  [[nodiscard]] SceneLoadState GetLoadState(SceneLoadTicket ticket) const;
  [[nodiscard]] bool CancelSceneLoad(SceneLoadTicket ticket);

  // Preparation joins its jobs before returning. It can span frames after
  // that point without borrowing frame storage or reserving ECS entities.
  [[nodiscard]] bool PrepareSceneResource(resource::SceneResourceId id);
  [[nodiscard]] bool PrepareSceneResource(CTStringView asset_path);
  [[nodiscard]] bool HasPreparedScene() const { return prepared_ && !busy_; }
  [[nodiscard]] bool PublishPreparedScene();
  void DiscardPreparedScene();

  const SceneInstance& GetSceneInstance() const noexcept { return instance_; }

 protected:
  void OnInitialize() override;
  void OnPrepareShutdown() override;
  void OnShutdown() override;

 private:
  void FinishPreparation();
  void DrainPreparation();
  [[nodiscard]] bool CanBeginLoad() const {
    return IsRunning() && !busy_ && !request_ && !prepared_ &&
           instance_.GetState() == SceneInstanceState::Empty;
  }

  SceneComponentRegistry components_{memory::GetDefaultAllocator()};
  SceneMemoryContext memory_context_{};
  internal::PreparedScene* prepared_{nullptr};
  internal::SceneLoadRequest* request_{nullptr};
  SceneLoadTicket ticket_{};
  SceneLoadState load_state_{SceneLoadState::Invalid};
  SceneInstance instance_{memory_context_.GetAllocator()};
  // Game callbacks must not recursively discard or replace their own load.
  bool busy_{false};
};
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SCENE_SCENE_MANAGER_H_
