// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "sandbox_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "scene_components.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/scene/scene_manager.h"

namespace comet {
namespace sandbox {
namespace {
using scene::SceneComponentContext;

// Both settings are plain values. The ECS owns the copy after attachment.
template <typename T>
struct SettingsHandler {
  static bool Attach(
      const SceneComponentContext&, entity::EntityId owner, const T& settings) {
    entity::EntityManager::Get().AddComponents(owner, settings);
    return true;
  }
};

struct ControlsHandler : SettingsHandler<CameraControls> {
  static bool Validate(
      const SceneComponentContext& context, const CameraControls&) {
    const auto* camera{resource::FindSceneComponent(
        context.scene.cameras, context.entity_index)};
    return camera && camera->data.is_main;
  }
};

struct SunHandler : SettingsHandler<SunOrientation> {
  static bool Validate(
      const SceneComponentContext& context, const SunOrientation&) {
    // Sandbox has a single environment, so two owners would be ambiguous.
    return context.owner_count == 1;
  }
};
}  // namespace

bool RegisterSceneComponents() {
  auto& scenes{scene::SceneManager::Get()};
  if (!scenes.RegisterComponent<CameraControls, ControlsHandler>())
    return false;
  return scenes.RegisterComponent<SunOrientation, SunHandler>();
}
}  // namespace sandbox
}  // namespace comet
