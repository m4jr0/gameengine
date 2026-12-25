// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "catch2/catch_test_macros.hpp"
#include "comet/core/math/geometry.h"
#include "comet/core/math/numeric_utils.h"
#include "comet/runtime/camera/camera_manager.h"
#include "comet/runtime/conf/conf_manager.h"
#include "comet/runtime/conf/config_keys.h"
#include "comet/runtime/continuation/continuation_manager.h"
#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/environment/environment_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/geometry/geometry_manager.h"
#include "comet/runtime/input/input_event.h"
#include "comet/runtime/light/light_manager.h"
#include "comet/runtime/resource/resource_manager.h"
#include "comet/runtime/scene/scene_manager.h"
#include "sandbox.h"

namespace comet::sandbox {
namespace {
using scene::SceneInstanceState;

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
    if (instance.GetState() == SceneInstanceState::Loading) Advance();
    if (instance.GetState() == SceneInstanceState::Loaded)
      (void)scenes.UnloadSceneResource();
    if (instance.GetState() == SceneInstanceState::Unloading) Advance();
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

TEST_CASE_METHOD(
    SandboxFixture, "Sandbox applies authored settings only after scene commit",
    "[sandbox][scene]") {
  const auto scroll_distance{[] {
    const auto& cameras{camera::CameraManager::Get()};
    const auto camera{cameras.GetMainCamera()};
    const auto start{cameras.GetPosition(camera)};
    event::EventManager::Get().FireEventNow<input::MouseScrollEvent>(0.0, 1.0);
    return math::GetMagnitude(cameras.GetPosition(camera) - start);
  }};
  const auto baseline{entities.GetEntityCount()};
  const auto initial{environment.GetAzimuthOffsetRadians()};
  for (const auto path :
       {COMET_CTSTRING_VIEW("negative.cscene"),
        COMET_CTSTRING_VIEW("secondary.cscene"),
        COMET_CTSTRING_VIEW("angle.cscene"),
        COMET_CTSTRING_VIEW("duplicate.cscene")}) {
    CHECK_FALSE(scenes.LoadSceneResource(path));
    REQUIRE(instance.GetState() == SceneInstanceState::Empty);
    CHECK_FALSE(entities.HasPendingStructuralChanges());
  }

  game.OnLogicUpdate(0.0);
  REQUIRE(instance.GetState() == SceneInstanceState::Loading);
  CHECK(environment.GetAzimuthOffsetRadians() == initial);
  Advance();
  REQUIRE(instance.GetState() == SceneInstanceState::Loaded);
  game.OnLogicUpdate(0.0);
  CHECK(
      environment.GetAzimuthOffsetRadians() == math::ConvertToRadians(-180.0f));
  usize camera_count{0};
  entities.ForEach<CameraControls>(
      [&](entity::EntityId, const CameraControls& controls) {
        ++camera_count;
        CHECK(controls.keyboard_movement == .05f);
        CHECK(controls.mouse_rotation == .0005f);
      });
  CHECK(camera_count == 1);
  CHECK(math::AreNearlyEqual(scroll_distance(), .25f));

  REQUIRE(scenes.UnloadSceneResource());
  Advance();
  game.OnLogicUpdate(0.0);
  CHECK(environment.GetAzimuthOffsetRadians() == initial);
  CHECK(entities.GetEntityCount() == baseline);
  CHECK(math::AreNearlyEqual(scroll_distance(), 1.0f));
}
}  // namespace
}  // namespace comet::sandbox
