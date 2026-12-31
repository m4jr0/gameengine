// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/runtime/animation/animation_manager.h"
#include "live.h"
#include "tests/sandbox_fixture.h"

namespace comet {
namespace sandbox {
namespace {
using scene::SceneInstanceState;

// Rust supplies both the cooked snapshot and the live command stream.
TEST_CASE_METHOD(SandboxFixture, "Live camera and independent Eve copies") {
  game.OnLogicUpdate(0.0);
  Advance();
  game.OnLogicUpdate(0.0);
  REQUIRE(instance.GetState() == SceneInstanceState::Loaded);
  const auto baseline{entities.GetEntityCount()};
  auto& cameras{camera::CameraManager::Get()};
  const auto camera{cameras.GetMainCamera()};
  const auto start{cameras.GetPosition(camera)};
  const auto rotation{cameras.GetRotation(camera)};
  preview::LiveScene live{};
  const auto step{[&] {
    REQUIRE(live.Tick());
    Advance();
  }};

  step();
  CHECK(cameras.GetPosition(camera) != start);
  step();
  CHECK(cameras.GetRotation(camera) != rotation);
  step();
  CHECK(cameras.GetFov(camera) == 62.f);
  step();  // Spawn the first Eve.
  step();  // Move her.
  const auto first{live.Root(0)};
  REQUIRE(entities.IsEntity(first));
  const auto* pose{entities.GetComponent<transform::TransformComponent>(first)};
  REQUIRE(pose);
  CHECK(math::Vec3{pose->local[3]} == math::Vec3{3.f, 2.f, 1.f});
  step();  // Spawn a second Eve.
  step();  // Reset the camera while both are alive.
  CHECK(cameras.GetPosition(camera) == start);
  const auto second{live.Root(1)};
  REQUIRE(entities.IsEntity(second));
  REQUIRE(first != second);
  const auto* a{entities.GetComponent<animation::AnimationComponent>(first)};
  const auto* b{entities.GetComponent<animation::AnimationComponent>(second)};
  REQUIRE(a);
  REQUIRE(b);
  CHECK(a != b);
  CHECK(a->clip_handle == b->clip_handle);

  step();
  CHECK_FALSE(entities.IsEntity(second));
  CHECK(entities.IsEntity(first));
  step();
  step();
  CHECK_FALSE(entities.IsEntity(first));
  CHECK(entities.GetEntityCount() == baseline);
  CHECK(cameras.GetMainCamera() == camera);
}
}  // namespace
}  // namespace sandbox
}  // namespace comet
