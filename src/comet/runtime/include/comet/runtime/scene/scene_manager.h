// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SCENE_SCENE_MANAGER_H_
#define COMET_RUNTIME_SCENE_SCENE_MANAGER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <atomic>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/runtime/event/event.h"
#include "comet/runtime/event/event_manager.h"
#include "comet/runtime/manager.h"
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

  void LoadScene();
  // Cooked scene lifecycle. Call from the serialized logic update.
  // Unloading releases all authored scene entities and owned handles.
  [[nodiscard]] bool LoadSceneResource(CTStringView asset_path);
  [[nodiscard]] bool LoadSceneResource(resource::SceneResourceId id);
  [[nodiscard]] bool UnloadSceneResource();
  const SceneInstance& GetSceneInstance() const noexcept { return instance_; }
  usize GetExpectedEntityCount() const;

 protected:
  void OnInitialize() override;
  void OnShutdown() override;

 private:
  void OnEvent(const event::Event& event);

  void RegisterEvents();
  void UnregisterEvents();

  SceneMemoryContext memory_context_{};
  SceneInstance instance_{memory_context_.GetAllocator()};
  bool sandbox_load_requested_{false};
  bool sandbox_loading_{false};
  bool sandbox_active_{false};
  event::EventListenerId scene_load_request_listener_id_{
      event::kInvalidEventListenerId};
};
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SCENE_SCENE_MANAGER_H_
