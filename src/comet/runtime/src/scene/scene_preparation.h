// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SRC_SCENE_SCENE_PREPARATION_H_
#define COMET_RUNTIME_SRC_SCENE_SCENE_PREPARATION_H_

#include "scene_handlers.generated.h"

namespace comet {
namespace scene {
namespace internal {
// All borrowed mesh and component data is pinned until the handlers retire.
// Nothing here references a logic packet, ECS ID or SceneInstance.
class PreparedScene {
 private:
  using Scenes = resource::SceneResourceHandler;
  PreparedScene(memory::Allocator& storage, Scenes& scenes,
                resource::SceneResourceId id)
      : handle_{scenes.Load(id)},
        lease_{scenes, handle_},
        scene{handle_ ? scenes.Get(handle_) : nullptr},
        handlers{storage} {}

  // The scene must outlive every handler, even after a partial decode.
  Scenes::LoadedHandle handle_{};
  resource::internal::LoadedResourceScope<Scenes> lease_;

 public:
  PreparedScene(memory::Allocator& storage, resource::SceneResourceId id)
      : PreparedScene{storage, *resource::ResourceManager::Get().GetScenes(),
                      id} {}

  [[nodiscard]] bool Prepare(const SceneComponentRegistry* registry,
                             const std::atomic_bool* cancelled = nullptr) {
    return scene && handlers.Prepare(*scene, registry, cancelled);
  }

  const resource::SceneResource* scene{nullptr};
  SceneComponentHandlers handlers;
};
}  // namespace internal
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SRC_SCENE_SCENE_PREPARATION_H_
