// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/fiber/fiber_context.h"
#include "comet/core/memory/allocator/default_allocator.h"
#include "comet/runtime/event/event_manager.h"
#ifdef COMET_PROFILING
#include "comet/runtime/profiler/profiler_manager.h"
#endif  // COMET_PROFILING
#include "engine/test_allocator.h"
#include "tests/sandbox_fixture.h"

namespace comet {
namespace sandbox {
namespace {
using Clock = std::chrono::steady_clock;
using scene::SceneLoadState;
constexpr usize kSamples{20};
constexpr usize kSpawnCount{2048};

struct Timings {
  std::array<double, kSamples> ms{};

  void Record(usize i, Clock::time_point start) {
    ms[i] =
        std::chrono::duration<double, std::milli>(Clock::now() - start).count();
  }

  void Report(const char* operation) {
    static_assert(kSamples >= 2 && kSamples % 2 == 0);
    constexpr usize kMiddle{kSamples / 2};
    constexpr usize kP95{(95 * kSamples + 99) / 100 - 1};
    std::ranges::sort(ms);
    std::printf(
        "%s median %.3f ms, p95 %.3f ms\n", operation,
        (ms[kMiddle - 1] + ms[kMiddle]) / 2, ms[kP95]);
  }
};

TEST_CASE_METHOD(
    SandboxFixture, "Repeated async Sandbox loads and scope churn",
    "[stress]") {
#ifdef COMET_PROFILING
  struct ProfilerScope {
    ProfilerScope() { profiler::ProfilerManager::Get().Initialize(); }
    ~ProfilerScope() { profiler::ProfilerManager::Get().Shutdown(); }
  } profiler_scope{};
#endif  // COMET_PROFILING
  constexpr auto path{COMET_CTSTRING_VIEW("scenes/sandbox.cscene")};
  auto& allocator{
      static_cast<comettests::TestAllocator&>(memory::GetDefaultAllocator())};
  auto& frames{frame::FrameManager::Get()};
  auto& cameras{camera::CameraManager::Get()};
  const auto& geometry_manager{geometry::GeometryManager::Get()};
  const auto original_camera{cameras.GetMainCamera()};
  const auto step{[&] {
    // Light change sets live in the double-frame arena. Consume them
    // before EndFrame flushes the ECS and swaps that arena.
    event::EventManager::Get().FireAllEvents();
    light::LightManager::Get().Update(frames.GetLogicFramePacket());
    frames.Update();
    scenes.Update();
  }};
  const auto wait{[&](scene::SceneLoadTicket ticket) {
    // Exercise frame-arena reuse while the worker still owns preparation.
    for (usize i{0}; i < 3; ++i) {
      if (scenes.GetLoadState(ticket) != SceneLoadState::Preparing) break;
      fiber::Yield();
      step();
    }
    const auto deadline{Clock::now() + std::chrono::seconds{10}};
    while (Clock::now() < deadline) {
      fiber::Yield();
      scenes.Update();
      const auto status{scenes.GetLoadState(ticket)};
      if (status != SceneLoadState::Preparing &&
          status != SceneLoadState::Cancelling) {
        return status;
      }
    }
    return SceneLoadState::Invalid;
  }};

  Timings load{}, spawn{}, unload{};
  const auto world{entities.Generate()};
  step();
  const auto baseline{entities.GetEntityCount()};
  std::array<entity::EntityId, kSpawnCount> ids{};
  usize initial_live{0};
  usize initial_bytes{0};
  usize initial_calls{0};
  usize initial_capacity{0};
  scene::SceneLoadTicket previous{};

  // Warm up the frame buffers, resource slots and ECS high-water marks.
  constexpr usize kWarmup{4};
  for (usize round{0}; round < kWarmup + kSamples; ++round) {
    CAPTURE(round);
    const auto cancel{scenes.LoadSceneAsync(path)};
    REQUIRE(cancel);
    CHECK_FALSE(scenes.CancelSceneLoad(previous));
    if (round % 4 == 3) {
      REQUIRE(wait(cancel) == SceneLoadState::Publishing);
      REQUIRE(scenes.CancelSceneLoad(cancel));
      step();
      CHECK(cameras.GetMainCamera() == original_camera);
      step();
      REQUIRE(scenes.GetLoadState(cancel) == SceneLoadState::Cancelled);
      REQUIRE(entities.GetEntityCount() == baseline);
    } else {
      if (round % 2 == 0) fiber::Yield();
      REQUIRE(scenes.CancelSceneLoad(cancel));
      REQUIRE(wait(cancel) == SceneLoadState::Cancelled);
    }
    CHECK_FALSE(entities.HasPendingStructuralChanges());

    const auto start{Clock::now()};
    const auto ticket{scenes.LoadSceneAsync(path)};
    REQUIRE(ticket);
    REQUIRE(wait(ticket) == SceneLoadState::Publishing);
    step();
    if (round >= kWarmup) load.Record(round - kWarmup, start);
    REQUIRE(scenes.GetLoadState(ticket) == SceneLoadState::Loaded);
    REQUIRE(cameras.GetMainCamera() != original_camera);
    REQUIRE_FALSE(scenes.Despawn(world));
    previous = ticket;
    geometry::MeshHandle mesh{};
    entities.ForEach<geometry::MeshComponent>(
        [&](entity::EntityId, const geometry::MeshComponent& component) {
          mesh = component.mesh_handle;
        });
    REQUIRE(geometry_manager.TryGet(mesh));

    const auto begin_spawn{Clock::now()};
    for (auto& id : ids) id = scenes.Spawn();
    step();
    if (round >= kWarmup) spawn.Record(round - kWarmup, begin_spawn);
    for (const auto id : ids) REQUIRE(instance.Owns(id));
    // Mix pending creates, explicit removals and survivors on scope close.
    for (usize i{0}; i < ids.size(); i += 2) {
      REQUIRE(scenes.Despawn(ids[i]));
      REQUIRE_FALSE(scenes.Despawn(ids[i]));
    }
    const auto pending{scenes.Spawn()};
    REQUIRE(instance.Owns(pending));
    const auto camera{cameras.GetMainCamera()};
    const auto begin_unload{Clock::now()};
    REQUIRE(scenes.UnloadSceneResource());
    step();
    if (round >= kWarmup) unload.Record(round - kWarmup, begin_unload);
    REQUIRE(instance.GetState() == scene::SceneInstanceState::Empty);
    REQUIRE(entities.GetEntityCount() == baseline);
    REQUIRE(entities.IsEntity(world));
    CHECK_FALSE(entities.IsEntity(pending));
    CHECK_FALSE(cameras.IsAlive(camera));
    CHECK_FALSE(geometry_manager.TryGet(mesh));
    CHECK(cameras.GetMainCamera() == original_camera);
    for (const auto id : ids) REQUIRE_FALSE(entities.IsEntity(id));

    if (round + 1 == kWarmup) {
      initial_live = allocator.live.load();
      initial_bytes = allocator.bytes.load();
      initial_calls = allocator.calls.load();
      initial_capacity = entities.GetEntityCapacity();
    }
  }
  load.Report("Request through publication");
  spawn.Report("Spawn and flush 2048 entities");
  unload.Report("Unload and flush");
  std::printf(
      "System allocations: %zu calls, %zu bytes, live %zu -> %zu, "
      "ECS capacity %zu -> %zu\n",
      allocator.calls.load() - initial_calls,
      allocator.bytes.load() - initial_bytes, initial_live,
      allocator.live.load(), initial_capacity, entities.GetEntityCapacity());
  CHECK(entities.GetEntityCapacity() == initial_capacity);
  CHECK(allocator.live.load() == initial_live);
  entities.Destroy(world);
  step();

  // Shutdown joins the final worker even when there is no further frame.
  const auto last{scenes.LoadSceneAsync(path)};
  REQUIRE(last);
  scenes.PrepareShutdown();
  CHECK(scenes.GetLoadState(last) == SceneLoadState::Cancelled);
  CHECK_FALSE(entities.HasPendingStructuralChanges());
}
}  // namespace
}  // namespace sandbox
}  // namespace comet
