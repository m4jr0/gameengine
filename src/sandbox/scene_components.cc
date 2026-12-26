// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "sandbox_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "scene_components.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/math_scalar.h"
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

bool IsSensitivityValid(f32 value) {
  return math::IsFinite(value) && value >= .0f;
}

struct ControlsHandler : SettingsHandler<CameraControls> {
  static bool Validate(
      const SceneComponentContext& context, const CameraControls& controls) {
    const auto* camera{resource::FindSceneComponent(
        context.scene.cameras, context.entity_index)};
    if (!camera || !camera->data.is_main) return false;
    return IsSensitivityValid(controls.keyboard_movement) &&
           IsSensitivityValid(controls.mouse_orbit) &&
           IsSensitivityValid(controls.mouse_rotation) &&
           IsSensitivityValid(controls.mouse_pan) &&
           IsSensitivityValid(controls.mouse_zoom) &&
           IsSensitivityValid(controls.mouse_scroll);
  }
};

struct SunHandler : SettingsHandler<SunOrientation> {
  static bool Validate(
      const SceneComponentContext& context, const SunOrientation& sun) {
    const auto degrees{sun.azimuth_offset_degrees};
    if (!math::IsFinite(degrees) || degrees < -180.0f || degrees > 180.0f)
      return false;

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
