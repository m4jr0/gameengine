// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include <cmath>

#include "catch2/catch_test_macros.hpp"

#include "comet/core/math/geometry.h"
#include "comet/runtime/conf/conf_manager.h"
#include "comet/runtime/conf/config_keys.h"
#include "comet/runtime/continuation/continuation_manager.h"
#include "comet/runtime/entity/factory/entity_factory_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/geometry/geometry_manager.h"
#include "comet/runtime/resource/resource_manager.h"

namespace {
using namespace comet;

struct ModelFixture {
  TString saved_path{conf::ConfManager::Get().GetTStr(conf::kResourceRootPath)};
  entity::EntityId roots[2]{entity::kInvalidEntityId, entity::kInvalidEntityId};

  ModelFixture() {
    conf::ConfManager::Get().SetTStr(conf::kResourceRootPath,
                                    COMET_TCHAR("resources"));
    resource::ResourceManager::Get().Initialize();
    geometry::GeometryManager::Get().Initialize();
    ContinuationManager::Get().Initialize();
    frame::FrameManager::Get().Initialize();
  }

  void Advance() {
    entity::EntityManager::Get().Flush();
    ContinuationManager::Get().Poll(ContinuationPhase::AfterEndFrame);
  }

  void Destroy(usize index) {
    auto& entities{entity::EntityManager::Get()};
    if (entities.IsEntity(roots[index])) {
      entity::EntityFactoryManager::Get().GetModel()->DestroyStaticImmediate(
          roots[index]);
    }
    roots[index] = entity::kInvalidEntityId;
  }

  ~ModelFixture() {
    Advance();
    Destroy(0);
    Destroy(1);
    Advance();
    frame::FrameManager::Get().Shutdown();
    ContinuationManager::Get().Shutdown();
    geometry::GeometryManager::Get().Shutdown();
    resource::ResourceManager::Get().Shutdown();
    conf::ConfManager::Get().SetTStr(conf::kResourceRootPath, saved_path.GetCTStr());
  }
};

bool Near(const math::Mat4& a, const math::Mat4& b) {
  for (usize column{0}; column < 4; ++column) {
    for (usize row{0}; row < 4; ++row) {
      if (!(std::abs(a[column][row] - b[column][row]) <= 0.0001f)) {
        return false;
      }
    }
  }
  return true;
}
}  // namespace

TEST_CASE("Model factory preserves sharing and characterizes imported transforms",
          "[comet][model][factory]") {
  using namespace comet;
  ModelFixture fixture{};
  auto& entities{entity::EntityManager::Get()};
  const auto baseline{entities.GetEntityCount()};
  const auto* factory{entity::EntityFactoryManager::Get().GetModel()};
  const auto& geometry_manager{geometry::GeometryManager::Get()};
  auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
  REQUIRE(packet != nullptr);

  // The actual assetc output from the companion hierarchy fixture is used.
  for (auto& root : fixture.roots) {
    root = factory->GenerateStatic(COMET_CTSTRING_VIEW("hierarchy.gltf"));
    REQUIRE(root != entity::kInvalidEntityId);
  }
  fixture.Advance();
  REQUIRE(entities.GetEntityCount() == baseline + 14);
  REQUIRE(packet->added_geometries->GetSize() == 12);

  geometry::MeshHandle handles[2][6]{};
  entity::EntityId mesh_entities[2][6]{};
  for (const auto& added : *packet->added_geometries) {
    REQUIRE((added.model_entity_id == fixture.roots[0] ||
             added.model_entity_id == fixture.roots[1]));
    const usize instance{added.model_entity_id == fixture.roots[0] ? 0u
                                                                   : 1u};
    const auto* mesh{geometry_manager.TryGet(added.mesh_handle)};
    REQUIRE(mesh != nullptr);
    const auto internal_id{static_cast<u32>(mesh->id)};
    REQUIRE(internal_id >= 1);
    REQUIRE(internal_id <= 6);
    REQUIRE_FALSE(handles[instance][internal_id - 1]);
    handles[instance][internal_id - 1] = added.mesh_handle;
    mesh_entities[instance][internal_id - 1] = added.entity_id;

    const auto* transform{
        entities.GetComponent<transform::TransformComponent>(added.entity_id)};
    REQUIRE(transform != nullptr);
    CHECK(Near(transform->global, added.transform));
    if (internal_id == 2) {
      // The fixture expects T(2,0,0) * T(0,3,0) * Rz(90) * S(2,3,1)
      // * T(1,0,0). The importer stores that accumulated matrix as local;
      // RegisterStaticGeometry then multiplies it by the parent again.
      const math::Mat4 expected{0.0f, 2.0f, 0.0f, 0.0f,
                                -3.0f, 0.0f, 0.0f, 0.0f,
                                0.0f, 0.0f, 1.0f, 0.0f,
                                2.0f, 5.0f, 0.0f, 1.0f};
      auto observed{expected};
      observed[3][1] = 9.0f;
      CHECK(Near(transform->local, expected));
      CHECK(Near(added.transform, observed));
      CHECK_FALSE(Near(added.transform, expected));
    } else {
      const math::Vec3 expected_translations[]{
          {2.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 4.0f}, {0.0f, 0.0f, 4.0f},
          {0.0f, 0.0f, 6.0f}, {-4.0f, 0.0f, 0.0f}};
      CHECK(Near(added.transform, math::ToTranslateMatrix(
                                      expected_translations[internal_id - 1])));
    }
  }

  for (usize i{0}; i < 6; ++i) {
    REQUIRE(handles[0][i]);
    CHECK(handles[0][i] == handles[1][i]);
    CHECK(mesh_entities[0][i] != mesh_entities[1][i]);
    CHECK(geometry_manager.Get(handles[0][i])->ref_count.load() == 2);
  }
  for (usize instance{0}; instance < 2; ++instance) {
    CHECK(entities.GetParentId(mesh_entities[instance][1]) ==
          mesh_entities[instance][0]);
    for (const usize i : {0u, 2u, 3u, 4u, 5u}) {
      CHECK(entities.GetParentId(mesh_entities[instance][i]) ==
            fixture.roots[instance]);
    }
    // Shared source geometry is duplicated within each model resource.
    CHECK(handles[instance][0] != handles[instance][5]);
  }

  // Removing one whole model releases just its references to shared meshes.
  fixture.Destroy(0);
  REQUIRE(packet->removed_geometries->GetSize() == 6);
  fixture.Advance();
  CHECK(entities.GetEntityCount() == baseline + 7);
  for (usize i{0}; i < 6; ++i) {
    CHECK_FALSE(entities.IsEntity(mesh_entities[0][i]));
    CHECK(entities.IsEntity(mesh_entities[1][i]));
    const auto* mesh{geometry_manager.TryGet(handles[1][i])};
    REQUIRE(mesh != nullptr);
    CHECK(mesh->ref_count.load() == 1);
  }

  fixture.Destroy(1);
  CHECK(packet->removed_geometries->GetSize() == 12);
  fixture.Advance();
  CHECK(entities.GetEntityCount() == baseline);
  for (const auto handle : handles[1]) {
    CHECK(geometry_manager.TryGet(handle) == nullptr);
  }
}
