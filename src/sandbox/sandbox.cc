// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "sandbox_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "sandbox.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/logger/logging.h"
#include "comet/core/math/geometry.h"
#include "comet/runtime/camera/camera_manager.h"
#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/environment/environment_manager.h"
#include "comet/runtime/scene/scene_manager.h"
#include "comet/runtime/time/time_manager.h"
#include "scene_components.h"

namespace comet {
namespace sandbox {
namespace {
constexpr auto kStartupScene{COMET_CTSTRING_VIEW("scenes/sandbox.cscene")};
}  // namespace

void Sandbox::OnInitialize() {
  if (!RegisterSceneComponents()) {
    COMET_LOG_ERROR(LoggerType::Engine, "Sandbox::OnInitialize",
                    "failed to register Sandbox scene components");
    return;
  }
  camera_handler_.Initialize();
  scene_state_ = SceneState::Pending;
}

void Sandbox::OnUpdate(f64) {
  if (camera_handler_.IsInitialized()) camera_handler_.Update();
}

void Sandbox::OnLogicUpdate(f64) {
  auto& scenes{scene::SceneManager::Get()};
  if (scene_state_ == SceneState::Pending) {
    if (!scenes.LoadSceneResource(kStartupScene)) {
      COMET_LOG_ERROR(LoggerType::Engine, "Sandbox::OnLogicUpdate",
                      "failed to load the Sandbox scene");
      scene_state_ = SceneState::Inactive;
      return;
    }
    scene_state_ = SceneState::Loading;
  }

  const auto state{scenes.GetSceneInstance().GetState()};
  if (scene_state_ == SceneState::Loading &&
      state == scene::SceneInstanceState::Loaded) {
    OnSceneReady();
    scene_state_ = SceneState::Active;
  }

  if (scene_state_ != SceneState::Active) return;
  if (state != scene::SceneInstanceState::Loaded) {
    ResetSceneSettings();
    stress_.Clear();
    scene_state_ = SceneState::Inactive;
    return;
  }
  stress_.Update(time::TimeManager::Get().GetUnscaledDeltaTime());
}

void Sandbox::OnSceneReady() {
  // Apply settings only after the scene commits. A rejected load must leave
  // the current controls and environment untouched.
  const auto& entities{entity::EntityManager::Get()};
  entities.ForEach<CameraControls>(
      [this](entity::EntityId, const CameraControls& controls) {
        camera_handler_.SetControls(controls);
      });

  auto& environment{environment::EnvironmentManager::Get()};
  previous_azimuth_ = environment.GetAzimuthOffsetRadians();
  entities.ForEach<SunOrientation>(
      [&environment](entity::EntityId, const SunOrientation& sun) {
        environment.SetAzimuthOffsetRadians(
            math::ConvertToRadians(sun.azimuth_offset_degrees));
      });

#ifdef COMET_DEBUG
  // The scene has selected its authored main camera at this point.
  auto& cameras{camera::CameraManager::Get()};
  const auto debug_camera{cameras.GetDebugCamera()};
  cameras.SetResetPose(debug_camera, cameras.GetResetPose(cameras.GetMainCamera()));
  cameras.Reset(debug_camera);
#endif  // COMET_DEBUG
}

void Sandbox::ResetSceneSettings() {
  camera_handler_.SetControls(CameraControls{});
  environment::EnvironmentManager::Get().SetAzimuthOffsetRadians(previous_azimuth_);
}

void Sandbox::OnShutdown() {
  if (scene_state_ == SceneState::Active) ResetSceneSettings();
  // The frame loop has ended. Comet tears down the remaining scene and ECS.
  scene_state_ = SceneState::Inactive;
  if (camera_handler_.IsInitialized()) camera_handler_.Shutdown();
}
}  // namespace sandbox
}  // namespace comet
