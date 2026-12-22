// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "sandbox_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "scene_stress.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/job/job_utils.h"
#include "comet/core/job/scheduler.h"
#include "comet/data/resource/common.h"
#include "comet/runtime/entity/component.h"
#include "comet/runtime/entity/entity_changes_fence.h"
#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/entity/factory/entity_factory_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/transform/component/transform_component.h"
#include "comet/runtime/transform/transform.h"

namespace comet {
namespace sandbox {
namespace {
constexpr bool kIsRenderProxyStressEnabled{false};
constexpr bool kIsMeshStressEnabled{false};
constexpr bool kIsComponentStressEnabled{false};

constexpr auto kGridModel{COMET_CTSTRING_VIEW("models/eve/eve.gltf")};
constexpr f32 kGridSpacing{2.5f};

struct TestPositionComponent {
  entity::EntityId entity_id{entity::kInvalidEntityId};
  f32 x{0};
  f32 y{0};
  f32 z{0};
};

struct TestVelocityComponent {
  entity::EntityId entity_id{entity::kInvalidEntityId};
  f32 x{0};
  f32 y{0};
  f32 z{0};
};

struct TestHealthComponent {
  entity::EntityId entity_id{entity::kInvalidEntityId};
  s32 hp{100};
};

struct TestMarkerComponent {
  entity::EntityId entity_id{entity::kInvalidEntityId};
};

struct TestBigComponent {
  entity::EntityId entity_id{entity::kInvalidEntityId};
  u64 payload[16]{};
};

static_assert(entity::is_component_v<TestPositionComponent>);
static_assert(entity::is_component_v<TestVelocityComponent>);
static_assert(entity::is_component_v<TestHealthComponent>);
static_assert(entity::is_component_v<TestMarkerComponent>);
static_assert(entity::is_component_v<TestBigComponent>);

void MarkMeshesDirty() {
  auto& entity_manager{entity::EntityManager::Get()};
  auto& frame_manager{frame::FrameManager::Get()};

  entity_manager
      .ForEach<geometry::MeshComponent, transform::TransformComponent>(
          [&](entity::EntityId entity_id, geometry::MeshComponent& mesh_cmp,
              transform::TransformComponent&) {
            frame_manager.GetLogicFramePacket()->RegisterDirtyMesh(entity_id,
                                                                   &mesh_cmp);
          });
}

void StressComponentAddRemove() {
  auto& entity_manager{entity::EntityManager::Get()};

  constexpr usize kEntityCount{512};
  constexpr usize kIterationCount{2048};

  auto& entities{
      *COMET_FRAME_ARRAY_WITH_CAPACITY(entity::EntityId, kEntityCount)};
  entities.Resize(kEntityCount);

  for (usize i{0}; i < kEntityCount; ++i) {
    const auto id{entity_manager.Generate()};
    entities[i] = id;

    entity_manager.AddComponents(
        id, TestPositionComponent{id, static_cast<f32>(i), .0f, .0f},
        TestHealthComponent{id, 100});
  }

  entity_manager.Flush();

  [[maybe_unused]] const auto baseline_count{entity_manager.GetEntityCount()};

  for (usize iteration{0}; iteration < kIterationCount; ++iteration) {
    for (usize i{0}; i < kEntityCount; ++i) {
      const auto id{entities[i]};

      switch ((iteration + i) % 8) {
        case 0:
          entity_manager.AddComponents(
              id, TestVelocityComponent{id, 1.0f, 2.0f, 3.0f});
          break;

        case 1:
          entity_manager.RemoveComponents<TestVelocityComponent>(id);
          break;

        case 2:
          entity_manager.AddComponents(id, TestMarkerComponent{id});
          break;

        case 3:
          entity_manager.RemoveComponents<TestMarkerComponent>(id);
          break;

        case 4:
          entity_manager.AddComponents(id, TestBigComponent{id});
          break;

        case 5:
          entity_manager.RemoveComponents<TestBigComponent>(id);
          break;

        case 6:
          entity_manager.RemoveComponents<
              TestVelocityComponent, TestMarkerComponent, TestBigComponent>(id);
          break;

        case 7:
          entity_manager.AddComponents(
              id, TestPositionComponent{id, 9.0f, 9.0f, 9.0f},
              TestHealthComponent{id, 42});
          break;
      }
    }

    entity_manager.Flush();

    COMET_ASSERT(entity_manager.GetEntityCount() == baseline_count,
                 "StressComponentAddRemove",
                 "entity count changed during component churn", "baseline",
                 baseline_count, "current", entity_manager.GetEntityCount());
  }

  for (const auto id : entities) {
    entity_manager.Destroy(id);
  }

  entity_manager.Flush();
}
}  // namespace


void SceneStress::Update(f64 delta_time) {
  if constexpr (kIsRenderProxyStressEnabled) {
    if (fence_.IsWaiting() && fence_.Poll()) PositionGrid();
  }
  if constexpr (kIsRenderProxyStressEnabled || kIsMeshStressEnabled) {
    timer_ += delta_time;
    if (timer_ >= 2.0) {
      timer_ = 0.0;
      if constexpr (kIsRenderProxyStressEnabled) {
        if (!fence_.IsWaiting()) {
          if (spawned_)
            DestroyGrid();
          else
            SpawnGrid();
        }
      }
      if constexpr (kIsMeshStressEnabled) MarkMeshesDirty();
    }
  }
  if constexpr (kIsComponentStressEnabled) StressComponentAddRemove();
}

void SceneStress::Clear() {
  if (spawned_) DestroyGrid();
  timer_ = 0.0;
}

void SceneStress::SpawnGrid() {
  // Join the factory calls before returning. Geometry registration and ECS
  // publication finish at the frame boundary before PositionGrid runs.
  auto& scheduler{job::Scheduler::Get()};
  job::CounterGuard guard{};
  for (auto& id : grid_) {
    scheduler.Kick(job::GenerateJobDescr(
        job::JobPriority::Normal,
        [](job::JobParamsHandle params) {
          auto& result{*reinterpret_cast<entity::EntityId*>(params)};
          result = entity::EntityFactoryManager::Get().GetModel()->GenerateSkeletal(
              kGridModel, resource::ResourceLifeSpan::Manual);
        },
        &id, job::JobStackSize::Large, guard.GetCounter(), "sandbox_grid"));
  }
  guard.Wait();
  spawned_ = true;
  fence_.Begin();
}

void SceneStress::PositionGrid() {
  auto& entities{entity::EntityManager::Get()};
  for (usize i{0}; i < grid_.GetSize(); ++i) {
    const auto id{grid_[i]};
    if (id == entity::kInvalidEntityId || !entities.IsEntity(id)) continue;
    auto* transform{entities.GetComponent<transform::TransformComponent>(id)};
    if (!transform) continue;
    const auto x{static_cast<f32>(i % kGridWidth_) * kGridSpacing};
    const auto z{static_cast<f32>(i / kGridWidth_) * kGridSpacing};
    transform::TranslateLocal(transform, math::Vec3{x, 0.0f, z});
  }
}

void SceneStress::DestroyGrid() {
  auto& entities{entity::EntityManager::Get()};
  for (const auto id : grid_) {
    if (id != entity::kInvalidEntityId && entities.IsEntity(id))
      entities.Destroy(id);
  }
  fence_.Reset();
  spawned_ = false;
}
}  // namespace sandbox
}  // namespace comet
