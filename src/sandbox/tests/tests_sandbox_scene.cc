// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/geometry.h"
#include "comet/core/math/numeric_utils.h"
#include "comet/core/math/quaternion.h"
#include "comet/runtime/animation/animation_manager.h"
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
#include "comet/runtime/transform/component/transform_component.h"
#include "sandbox.h"

namespace comet {
namespace sandbox {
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
        COMET_CTSTRING_VIEW("missing_camera.cscene"),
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
TEST_CASE_METHOD(
    SandboxFixture,
    "The shipped Sandbox resolves its meshes and both animated rigs",
    "[sandbox][content]") {
  const auto baseline{entities.GetEntityCount()};
  auto& cameras{camera::CameraManager::Get()};
  const auto previous_camera{cameras.GetMainCamera()};
  game.OnLogicUpdate(0.0);
  REQUIRE(instance.GetState() == SceneInstanceState::Loading);
  Advance();
  REQUIRE(instance.GetState() == SceneInstanceState::Loaded);
  game.OnLogicUpdate(0.0);

  const auto camera{cameras.GetMainCamera()};
  CHECK(camera != previous_camera);
  CHECK(cameras.GetPosition(camera) == math::Vec3{4.491f, 1.285f, 1.995f});
  // q and -q describe the same orientation.
  const math::Quat authored{.83385626f, .0f, .55189043f, .01003437f};
  CHECK(
      math::AreNearlyEqual(
          math::Abs(math::Dot(cameras.GetRotation(camera), authored)), 1.0f));
  CHECK(cameras.GetFov(camera) == 45.0f);
  CHECK(cameras.GetNearPlane(camera) == .1f);
  CHECK(cameras.GetFarPlane(camera) == 1000.0f);
  CHECK(
      math::AreNearlyEqual(
          environment.GetAzimuthOffsetRadians(),
          math::ConvertToRadians(-180.0f)));

  // The prefab roots keep the authored identities and instance transforms.
  constexpr scene::SceneEntityId kEve{
      0x461d1d2bc57455fcULL, 0x943a0079ff06a29dULL};
  constexpr scene::SceneEntityId kVampire{
      0x4d4e9a2bcd785191ULL, 0x92af57e742a502d4ULL};
  const auto check_character{[&](scene::SceneEntityId id, f32 x) {
    const auto owner{instance.GetEntity(id)};
    REQUIRE(entities.IsEntity(owner));
    const auto* pose{
        entities.GetComponent<transform::TransformComponent>(owner)};
    REQUIRE(pose);
    CHECK(math::Vec3{pose->global[3]} == math::Vec3{x, .0f, .0f});
    const auto* playback{
        entities.GetComponent<animation::AnimationComponent>(owner)};
    REQUIRE(playback);
    CHECK(playback->clip_handle);
    CHECK(playback->is_loop);
  }};
  check_character(kEve, 1.53f);
  check_character(kVampire, -1.02f);

  usize light_count{0};
  entities.ForEach<light::OwnedLightComponent>(
      [&](entity::EntityId, const light::OwnedLightComponent& component) {
        ++light_count;
        CHECK(light::LightManager::Get().IsAlive(component.handle));
      });
  CHECK(light_count == 4);

  const auto& geometry_manager{geometry::GeometryManager::Get()};
  usize static_count{0};
  usize skinned_count{0};
  entities.ForEach<geometry::MeshComponent>(
      [&](entity::EntityId, const geometry::MeshComponent& component) {
        const auto* mesh{geometry_manager.TryGet(component.mesh_handle)};
        REQUIRE(mesh);
        if (mesh->type == geometry::MeshType::Static) ++static_count;
        if (mesh->type == geometry::MeshType::Skinned) ++skinned_count;
      });
  CHECK(static_count == 103);
  CHECK(skinned_count == 2);
  auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
  light::LightManager::Get().Update(packet);
  usize sun_count{0};
  usize spot_count{0};
  for (const auto& added : *packet->added_lights) {
    if (added.props.type == light::LightType::Directional) {
      ++sun_count;
      CHECK(added.shadow.is_enabled);
      continue;
    }
    REQUIRE(added.props.type == light::LightType::Spot);
    ++spot_count;
    CHECK(added.props.intensity == 6.0f);
    CHECK(added.props.range == 12.0f);
    CHECK(math::AreNearlyEqual(added.props.direction.y, -1.0f));
  }

  CHECK(sun_count == 1);
  CHECK(spot_count == light_count);

  const auto meshes{packet->added_geometries->GetSize()};
  CHECK(meshes == static_count + skinned_count);
  packet->lag = .125;
  animation::AnimationManager::Get().Update(packet);
  REQUIRE(packet->matrix_palettes->GetSize() == 2);
  for (const auto& palette : *packet->matrix_palettes) {
    REQUIRE(palette.skinning_matrix_count > 0);
    REQUIRE(palette.skinning_matrices);
    for (usize i{0}; i < palette.skinning_matrix_count; ++i)
      CHECK(math::IsFinite(palette.skinning_matrices[i]));
  }

  // The frame allocator keeps both samples alive until the frame ends.
  // Match by owner so the test is independent of animation job order.
  const auto get_palette{[&](scene::SceneEntityId id) {
    const auto owner{instance.GetEntity(id)};
    for (const auto& binding : *packet->skinning_bindings) {
      if (binding.entity_id == owner)
        return packet->matrix_palettes->Get(binding.matrix_offset);
    }
    return animation::MatrixPalette{};
  }};
  const auto eve{get_palette(kEve)};
  const auto vampire{get_palette(kVampire)};
  packet->lag = .375;
  animation::AnimationManager::Get().Update(packet);
  const auto check_motion{
      [&](scene::SceneEntityId id, const animation::MatrixPalette& before) {
        const auto after{get_palette(id)};
        REQUIRE(before.skinning_matrix_count > 0);
        REQUIRE(before.skinning_matrix_count == after.skinning_matrix_count);
        REQUIRE(after.skinning_matrices);
        bool changed{false};
        for (usize i{0}; i < after.skinning_matrix_count; ++i) {
          CHECK(math::IsFinite(after.skinning_matrices[i]));
          changed |= before.skinning_matrices[i] != after.skinning_matrices[i];
        }
        CHECK(changed);
      }};
  check_motion(kEve, eve);
  check_motion(kVampire, vampire);

  REQUIRE(scenes.UnloadSceneResource());
  Advance();
  game.OnLogicUpdate(0.0);
  CHECK(instance.GetState() == SceneInstanceState::Empty);
  CHECK(packet->removed_geometries->GetSize() == meshes);
  CHECK(cameras.GetMainCamera() == previous_camera);
  CHECK_FALSE(cameras.IsAlive(camera));
  CHECK(entities.GetEntityCount() == baseline);
}
}  // namespace
}  // namespace sandbox
}  // namespace comet
