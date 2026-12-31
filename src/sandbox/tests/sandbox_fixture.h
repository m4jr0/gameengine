// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_SANDBOX_TESTS_SANDBOX_FIXTURE_H_
#define COMET_SANDBOX_TESTS_SANDBOX_FIXTURE_H_

#include "comet/runtime/camera/camera_manager.h"
#include "comet/runtime/conf/conf_manager.h"
#include "comet/runtime/conf/config_keys.h"
#include "comet/runtime/continuation/continuation_manager.h"
#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/environment/environment_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/geometry/geometry_manager.h"
#include "comet/runtime/light/light_manager.h"
#include "comet/runtime/resource/resource_manager.h"
#include "comet/runtime/scene/scene_manager.h"
#include "sandbox.h"

namespace comet {
namespace sandbox {
struct SandboxFixture {
  Sandbox game{};
  scene::SceneManager& scenes{scene::SceneManager::Get()};
  entity::EntityManager& entities{entity::EntityManager::Get()};
  environment::EnvironmentManager& environment{
      environment::EnvironmentManager::Get()};
  const scene::SceneInstance& instance{scenes.GetSceneInstance()};

  SandboxFixture() {
    conf::ConfManager::Get().SetTStr(
        conf::kResourceRootPath, COMET_TCHAR("resources"));
    resource::ResourceManager::Get().Initialize();
    geometry::GeometryManager::Get().Initialize();
    ContinuationManager::Get().Initialize();
    frame::FrameManager::Get().Initialize();
    camera::CameraManager::Get().Initialize();
    light::LightManager::Get().Initialize();
    scenes.Initialize();
    environment.Initialize();
    game.OnInitialize();
  }

  void Advance() {
    entities.Flush();
    ContinuationManager::Get().Poll(ContinuationPhase::AfterEndFrame);
    scenes.Update();
  }

  ~SandboxFixture() {
    game.OnShutdown();
    if (instance.GetState() == scene::SceneInstanceState::Loading) Advance();
    if (instance.GetState() == scene::SceneInstanceState::Loaded)
      (void)scenes.UnloadSceneResource();
    if (instance.GetState() == scene::SceneInstanceState::Unloading) Advance();
    environment.Shutdown();
    scenes.Shutdown();
    light::LightManager::Get().Shutdown();
    camera::CameraManager::Get().Shutdown();
    frame::FrameManager::Get().Shutdown();
    ContinuationManager::Get().Shutdown();
    geometry::GeometryManager::Get().Shutdown();
    resource::ResourceManager::Get().Shutdown();
  }
};
}  // namespace sandbox
}  // namespace comet

#endif  // COMET_SANDBOX_TESTS_SANDBOX_FIXTURE_H_
