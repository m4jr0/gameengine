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
#include "comet/runtime/environment/environment_manager.h"
#include "comet/runtime/scene/scene_manager.h"
#include "comet/runtime/time/time_manager.h"

namespace comet {
namespace sandbox {
namespace {
constexpr auto kStartupScene{COMET_CTSTRING_VIEW("scenes/sandbox.cscene")};
}  // namespace

void Sandbox::OnInitialize() {
  camera_handler_.Initialize();
  scene_state_ = SceneState::Pending;
}

void Sandbox::OnUpdate(f64) { camera_handler_.Update(); }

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
    stress_.Clear();
    scene_state_ = SceneState::Inactive;
    return;
  }
  stress_.Update(time::TimeManager::Get().GetUnscaledDeltaTime());
}

void Sandbox::OnSceneReady() {
  environment::EnvironmentManager::Get().SetAzimuthOffsetRadians(
      math::ConvertToRadians(-180.0f));
#ifdef COMET_DEBUG
  // The scene has selected its authored main camera at this point.
  auto& cameras{camera::CameraManager::Get()};
  const auto debug_camera{cameras.GetDebugCamera()};
  cameras.SetResetPose(debug_camera, cameras.GetResetPose(cameras.GetMainCamera()));
  cameras.Reset(debug_camera);
#endif  // COMET_DEBUG
}

void Sandbox::OnShutdown() {
  // The frame loop has ended. Comet tears down the remaining scene and ECS.
  scene_state_ = SceneState::Inactive;
  if (camera_handler_.IsInitialized()) camera_handler_.Shutdown();
}
}  // namespace sandbox
}  // namespace comet
