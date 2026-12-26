// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "tests_pch.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <chrono>
#include <cmath>
#include <thread>
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/geometry.h"
#include "comet/render/render_proxy_record_store.h"
#include "comet/runtime/animation/animation_manager.h"
#include "comet/runtime/conf/conf_manager.h"
#include "comet/runtime/conf/config_keys.h"
#include "comet/runtime/continuation/continuation_manager.h"
#include "comet/runtime/entity/factory/entity_factory_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/geometry/geometry_manager.h"
#include "comet/runtime/light/light_manager.h"
#include "comet/runtime/resource/resource_manager.h"
#include "comet/runtime/scene/scene_instance.h"
#include "comet/runtime/time/time_manager.h"
#include "comet/runtime/transform/transform.h"

namespace {
using namespace comet;

struct ModelFixture {
  TString saved_path{conf::ConfManager::Get().GetTStr(conf::kResourceRootPath)};
  entity::EntityId roots[2]{entity::kInvalidEntityId, entity::kInvalidEntityId};

  entity::EntityId skeletal_root{entity::kInvalidEntityId};

  ModelFixture() {
    conf::ConfManager::Get().SetTStr(conf::kResourceRootPath,
                                    COMET_TCHAR("resources"));
    resource::ResourceManager::Get().Initialize();
    geometry::GeometryManager::Get().Initialize();
    ContinuationManager::Get().Initialize();
    frame::FrameManager::Get().Initialize();
    light::LightManager::Get().Initialize();
    time::TimeManager::Get().Initialize();
    physics::PhysicsManager::Get().Initialize();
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
    if (entity::EntityManager::Get().IsEntity(skeletal_root)) {
      entity::EntityFactoryManager::Get().GetModel()->DestroySkeletalImmediate(
          skeletal_root);
    }
    Advance();
    physics::PhysicsManager::Get().Shutdown();
    time::TimeManager::Get().Shutdown();
    light::LightManager::Get().Shutdown();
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

TEST_CASE("Model factory preserves node hierarchy, transforms and sharing",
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
  REQUIRE(entities.GetEntityCount() == baseline + 28);
  REQUIRE(packet->added_geometries->GetSize() == 12);

  entity::EntityId nodes[2][7]{};
  usize node_counts[2]{};
  entities.ForEach<geometry::ModelNodeComponent>(
      [&](entity::EntityId id, geometry::ModelNodeComponent& node) {
        REQUIRE((node.model_entity_id == fixture.roots[0] ||
                 node.model_entity_id == fixture.roots[1]));
        const usize instance{node.model_entity_id == fixture.roots[0] ? 0u : 1u};
        REQUIRE(node.node_index < 7);
        nodes[instance][node.node_index] = id;
        ++node_counts[instance];
      });
  for (usize instance{0}; instance < 2; ++instance) {
    REQUIRE(node_counts[instance] == 7);
    CHECK(entities.GetParentId(nodes[instance][0]) == fixture.roots[instance]);
    const usize parents[]{0, 1, 2, 0, 4, 0};
    for (usize i{1}; i < 7; ++i) {
      CHECK(entities.GetParentId(nodes[instance][i]) == nodes[instance][parents[i - 1]]);
    }
  }

  const math::Mat4 expected[]{
      math::ToTranslateMatrix(math::Vec3{2.0f, 0.0f, 0.0f}),
      math::Mat4{0.0f, 2.0f, 0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 0.0f,
                 0.0f, 0.0f, 1.0f, 0.0f, 2.0f, 5.0f, 0.0f, 1.0f},
      math::ToTranslateMatrix(math::Vec3{0.0f, 0.0f, 4.0f}),
      math::ToTranslateMatrix(math::Vec3{0.0f, 0.0f, 4.0f}),
      math::ToTranslateMatrix(math::Vec3{0.0f, 0.0f, 6.0f}),
      math::ToTranslateMatrix(math::Vec3{-4.0f, 0.0f, 0.0f})};
  const usize expected_nodes[]{1, 3, 4, 4, 5, 6};
  const u32 expected_meshes[]{1, 1, 2, 3, 1, 1};
  geometry::MeshHandle handles[2][6]{};
  entity::EntityId mesh_entities[2][6]{};

  for (const auto& added : *packet->added_geometries) {
    REQUIRE((added.model_entity_id == fixture.roots[0] ||
             added.model_entity_id == fixture.roots[1]));
    const usize instance{added.model_entity_id == fixture.roots[0] ? 0u : 1u};
    const auto* mesh{geometry_manager.TryGet(added.mesh_handle)};
    REQUIRE(mesh != nullptr);
    const auto parent{entities.GetParentId(added.entity_id)};
    const auto internal_id{static_cast<u32>(mesh->id)};
    const auto* reference_cmp{
        entities.GetComponent<geometry::ModelMeshReferenceComponent>(added.entity_id)};
    REQUIRE(reference_cmp != nullptr);
    const auto reference{reference_cmp->reference_index};
    REQUIRE(reference < 6);
    CHECK(parent == nodes[instance][expected_nodes[reference]]);
    CHECK(internal_id == expected_meshes[reference]);
    REQUIRE_FALSE(handles[instance][reference]);
    handles[instance][reference] = added.mesh_handle;
    mesh_entities[instance][reference] = added.entity_id;
    const auto* transform{
        entities.GetComponent<transform::TransformComponent>(added.entity_id)};
    REQUIRE(transform != nullptr);
    CHECK(Near(transform->local, math::Mat4{1.0f}));
    CHECK(Near(transform->global, expected[reference]));
    CHECK(Near(added.transform, expected[reference]));
  }

  for (usize i{0}; i < 6; ++i) {
    REQUIRE(handles[0][i]);
    CHECK(handles[0][i] == handles[1][i]);
    CHECK(mesh_entities[0][i] != mesh_entities[1][i]);
    CHECK(geometry_manager.Get(handles[0][i])->ref_count.load() ==
          (expected_meshes[i] == 1 ? 8 : 2));
  }
  for (usize instance{0}; instance < 2; ++instance) {
    for (const usize i : {1u, 4u, 5u})
      CHECK(handles[instance][0] == handles[instance][i]);
    CHECK(handles[instance][2] != handles[instance][3]);
    CHECK(entities.GetComponent<geometry::MeshComponent>(nodes[instance][2]) == nullptr);
  }

  // A standalone mesh borrows the same imported geometry, without a model
  // component or imported transform hierarchy of its own.
  const auto* mesh_factory{entity::EntityFactoryManager::Get().GetMesh()};
  const auto model_id{resource::GenerateResourceIdFromPath<resource::StaticModelResource>(
      COMET_CTSTRING_VIEW("hierarchy.gltf"))};
  CHECK(mesh_factory->GenerateStatic(model_id, 999) == entity::kInvalidEntityId);
  const auto independent{mesh_factory->GenerateStatic(model_id, 1)};
  REQUIRE(independent != entity::kInvalidEntityId);
  fixture.Advance();
  auto* independent_mesh{entities.GetComponent<geometry::MeshComponent>(independent)};
  REQUIRE(independent_mesh != nullptr);
  CHECK(independent_mesh->mesh_handle == handles[0][0]);
  CHECK(independent_mesh->model_entity_id == independent);
  CHECK(entities.GetComponent<geometry::StaticModelComponent>(independent) == nullptr);
  CHECK(geometry_manager.Get(handles[0][0])->ref_count.load() == 9);
  REQUIRE(packet->added_geometries->GetSize() == 13);
  mesh_factory->DestroyStatic(independent);
  fixture.Advance();
  fixture.Advance();
  CHECK_FALSE(entities.IsEntity(independent));
  CHECK(geometry_manager.Get(handles[0][0])->ref_count.load() == 8);
  REQUIRE(packet->removed_geometries->GetSize() == 1);
  packet->removed_geometries->Clear();

  // A noncommuting root transform must remain correct on a physics update.
  const auto moved{math::ToTranslateMatrix(math::Vec3{10.0f, 0.0f, 0.0f})};
  auto* root_transform{
      entities.GetComponent<transform::TransformComponent>(fixture.roots[0])};
  REQUIRE(root_transform != nullptr);
  transform::SetLocalTransform(root_transform, moved);
  auto& clock{time::TimeManager::Get()};
  clock.SetTimeScale(1000.0f);
  std::this_thread::sleep_for(std::chrono::milliseconds{2});
  clock.Update();
  REQUIRE(clock.GetDeltaTime() >= clock.GetFixedDeltaTime());
  physics::PhysicsManager::Get().Update(packet);
  for (usize i{0}; i < 6; ++i) {
    const auto* first{entities.GetComponent<transform::TransformComponent>(mesh_entities[0][i])};
    const auto* second{entities.GetComponent<transform::TransformComponent>(mesh_entities[1][i])};
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    CHECK(Near(first->global, moved * expected[i]));
    CHECK(Near(second->global, expected[i]));
  }

  // Removing a model releases each reference, including repeated geometry.
  fixture.Destroy(0);
  REQUIRE(packet->removed_geometries->GetSize() == 6);
  fixture.Advance();
  CHECK(entities.GetEntityCount() == baseline + 14);
  for (usize i{0}; i < 7; ++i) CHECK_FALSE(entities.IsEntity(nodes[0][i]));
  for (usize i{0}; i < 6; ++i) {
    CHECK_FALSE(entities.IsEntity(mesh_entities[0][i]));
    CHECK(entities.IsEntity(mesh_entities[1][i]));
    const auto* mesh{geometry_manager.TryGet(handles[1][i])};
    REQUIRE(mesh != nullptr);
    CHECK(mesh->ref_count.load() == (expected_meshes[i] == 1 ? 4 : 1));
  }

  fixture.Destroy(1);
  CHECK(packet->removed_geometries->GetSize() == 12);
  fixture.Advance();
  CHECK(entities.GetEntityCount() == baseline);
  for (const auto handle : handles[1]) {
    CHECK(geometry_manager.TryGet(handle) == nullptr);
  }

  packet->added_geometries->Clear();
  packet->removed_geometries->Clear();
  fixture.skeletal_root = factory->GenerateSkeletal(COMET_CTSTRING_VIEW("animated_rig.gltf"));
  REQUIRE(fixture.skeletal_root != entity::kInvalidEntityId);
  fixture.Advance();
  REQUIRE(entities.GetEntityCount() == baseline + 5);
  REQUIRE(packet->added_geometries->GetSize() == 1);
  const auto& added{(*packet->added_geometries)[0]};
  CHECK(added.model_entity_id == fixture.skeletal_root);
  const auto skinned_handle{added.mesh_handle};
  const auto* skinned{geometry_manager.TryGet(skinned_handle)};
  REQUIRE(skinned != nullptr);
  CHECK(skinned->type == geometry::MeshType::Skinned);
  CHECK(Near(added.transform, math::Mat4{1.0f}));
  CHECK(entities.GetComponent<geometry::SkeletonComponent>(fixture.skeletal_root) != nullptr);
  factory->DestroySkeletalImmediate(fixture.skeletal_root);
  fixture.skeletal_root = entity::kInvalidEntityId;
  fixture.Advance();
  CHECK(entities.GetEntityCount() == baseline);
  CHECK(packet->removed_geometries->GetSize() == 1);
  CHECK(geometry_manager.TryGet(skinned_handle) == nullptr);

  // Reuse the initialized managers across model lifecycle checks.
  {
    packet->added_geometries->Clear();
    packet->removed_geometries->Clear();
    auto& animation_manager{animation::AnimationManager::Get()};
    const auto path{COMET_CTSTRING_VIEW("rig_without_clips.gltf")};
    fixture.skeletal_root = factory->GenerateSkeletal(path);
    REQUIRE(fixture.skeletal_root != entity::kInvalidEntityId);
    fixture.Advance();
    auto* animation_cmp{
        entities.GetComponent<animation::AnimationComponent>(fixture.skeletal_root)};
    REQUIRE(animation_cmp != nullptr);
    CHECK_FALSE(static_cast<bool>(animation_cmp->clip_handle));
    REQUIRE(packet->added_geometries->GetSize() == 1);
    const auto clipless_handle{packet->added_geometries->Get(0).mesh_handle};
    CHECK(packet->added_geometries->Get(0).mesh_type == geometry::MeshType::Skinned);

    animation_manager.Update(packet);
    REQUIRE(packet->skinning_bindings->GetSize() == 1);
    REQUIRE(packet->matrix_palettes->GetSize() == 1);
    const auto& binding{packet->skinning_bindings->Get(0)};
    CHECK(binding.entity_id == fixture.skeletal_root);
    CHECK(binding.joint_count == 0);
    const auto& palette{packet->matrix_palettes->Get(0)};
    CHECK(palette.skinning_matrix_count == 0);
    CHECK(palette.skinning_matrices == nullptr);
    factory->DestroySkeletalImmediate(fixture.skeletal_root);
    fixture.skeletal_root = entity::kInvalidEntityId;
    fixture.Advance();
    CHECK(geometry_manager.TryGet(clipless_handle) == nullptr);
    CHECK(entities.GetEntityCount() == baseline);
    packet->added_geometries->Clear();
    packet->removed_geometries->Clear();
    animation_manager.Update(packet);
    CHECK(packet->skinning_bindings->IsEmpty());
    CHECK(packet->matrix_palettes->IsEmpty());

    fixture.skeletal_root = factory->GenerateSkeletal(
        COMET_CTSTRING_VIEW("mixed_rig.gltf"));
    REQUIRE(fixture.skeletal_root != entity::kInvalidEntityId);
    fixture.Advance();
    REQUIRE(packet->added_geometries->GetSize() == 3);
    geometry::MeshHandle rigid_handle{};
    geometry::MeshHandle skinned_handle{};
    usize rigid_count{0};
    for (const auto& added : *packet->added_geometries) {
      const auto* mesh{geometry_manager.TryGet(added.mesh_handle)};
      REQUIRE(mesh != nullptr);
      CHECK(added.mesh_type == mesh->type);
      if (mesh->type == geometry::MeshType::Static) {
        if (rigid_count != 0) CHECK(added.mesh_handle == rigid_handle);
        rigid_handle = added.mesh_handle;
        ++rigid_count;
        CHECK(mesh->ref_count.load() == 2);
      } else {
        skinned_handle = added.mesh_handle;
        CHECK(mesh->ref_count.load() == 1);
      }
    }
    REQUIRE(rigid_count == 2);
    REQUIRE(skinned_handle);
    struct StoreGuard {
      render::RenderProxyRecordStore store{};
      StoreGuard() { store.Initialize(16); }
      ~StoreGuard() { store.Shutdown(); }
    } guard;

    animation_manager.Update(packet);
    guard.store.Update(packet);
    REQUIRE(guard.store.GetRenderProxyCount() == 3);
    for (const auto proxy_id : guard.store.GetActiveProxyIds()) {
      const auto& record{guard.store.GetRecord(proxy_id)};
      CHECK(record.local_data.skinning_offset == render::kInvalidSkinningOffset);
    }

    packet->added_geometries->Clear();
    const auto clip_id{animation::GenerateQualifiedAnimationClipId(
        COMET_CTSTRING_VIEW("mixed_rig.gltf"), "MoveJoint")};
    animation_manager.Play(fixture.skeletal_root, clip_id, 1.0f, false);
    REQUIRE(entities.GetComponent<animation::AnimationComponent>(
                fixture.skeletal_root)->clip_handle);
    packet->time += 0.5;
    animation_manager.Update(packet);
    REQUIRE(packet->matrix_palettes->GetSize() == 1);
    const auto& animated_palette{packet->matrix_palettes->Get(0)};
    REQUIRE(animated_palette.skinning_matrix_count == 5);
    CHECK_FALSE(Near(animated_palette.skinning_matrices[1], math::Mat4{1.0f}));
    guard.store.Update(packet);
    for (const auto proxy_id : guard.store.GetActiveProxyIds()) {
      const auto& record{guard.store.GetRecord(proxy_id)};
      CHECK(record.local_data.skinning_offset ==
            (record.mesh_type == geometry::MeshType::Skinned
                 ? 0u : render::kInvalidSkinningOffset));
    }

    animation_manager.DestroyAnimationComponent(
        entities.GetComponent<animation::AnimationComponent>(fixture.skeletal_root));
    animation_manager.Update(packet);
    guard.store.Update(packet);
    for (const auto proxy_id : guard.store.GetActiveProxyIds()) {
      CHECK(guard.store.GetRecord(proxy_id).local_data.skinning_offset ==
            render::kInvalidSkinningOffset);
    }

    factory->DestroySkeletalImmediate(fixture.skeletal_root);
    fixture.skeletal_root = entity::kInvalidEntityId;
    fixture.Advance();
    animation_manager.Update(packet);
    guard.store.Update(packet);
    CHECK(guard.store.IsEmpty());
    CHECK(geometry_manager.TryGet(rigid_handle) == nullptr);
    CHECK(geometry_manager.TryGet(skinned_handle) == nullptr);
    CHECK(entities.GetEntityCount() == baseline);
  }
  {
    packet->added_geometries->Clear();
    packet->removed_geometries->Clear();
    scene::SceneInstance authored{};
    const auto id{resource::GenerateResourceIdFromPath<resource::SceneResource>(
        COMET_CTSTRING_VIEW("authored_rig.cscene"))};
    REQUIRE(authored.Instantiate(id));
    fixture.Advance();
    authored.Update();
    REQUIRE(authored.GetState() == scene::SceneInstanceState::Loaded);
    const auto mesh_a{authored.GetEntity({0, 1})};
    const auto mesh_b{authored.GetEntity({0, 2})};
    const auto mesh_c{authored.GetEntity({0, 3})};
    const auto rig_a{authored.GetEntity({0, 4})};
    const auto rig_b{authored.GetEntity({0, 5})};
    const auto* a{entities.GetComponent<geometry::MeshComponent>(mesh_a)};
    const auto* b{entities.GetComponent<geometry::MeshComponent>(mesh_b)};
    const auto* c{entities.GetComponent<geometry::MeshComponent>(mesh_c)};
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    REQUIRE(c != nullptr);
    CHECK(a->model_entity_id == rig_a);
    CHECK(b->model_entity_id == rig_a);
    CHECK(c->model_entity_id == rig_b);
    CHECK(entities.GetComponent<transform::TransformComponent>(mesh_b)
              ->parent_entity_id == mesh_a);
    const auto handle{a->mesh_handle};
    CHECK(b->mesh_handle == handle);
    CHECK(c->mesh_handle == handle);
    REQUIRE(geometry_manager.TryGet(handle) != nullptr);
    CHECK(geometry_manager.TryGet(handle)->ref_count.load() == 3);
    const auto* anim_a{entities.GetComponent<animation::AnimationComponent>(rig_a)};
    const auto* anim_b{entities.GetComponent<animation::AnimationComponent>(rig_b)};
    REQUIRE(anim_a != nullptr);
    REQUIRE(anim_b != nullptr);
    CHECK(anim_a->clip_handle == anim_b->clip_handle);
    CHECK(anim_a->speed == 1.0f);
    CHECK(anim_b->speed == 2.0f);
    packet->time += 0.25;
    auto& animation_manager{animation::AnimationManager::Get()};
    animation_manager.Update(packet);
    REQUIRE(packet->skinning_bindings->GetSize() == 2);
    const animation::MatrixPalette* palette_a{nullptr};
    const animation::MatrixPalette* palette_b{nullptr};
    for (const auto& binding : *packet->skinning_bindings) {
      if (binding.entity_id == rig_a)
        palette_a = &packet->matrix_palettes->Get(binding.matrix_offset);
      if (binding.entity_id == rig_b)
        palette_b = &packet->matrix_palettes->Get(binding.matrix_offset);
    }
    REQUIRE(palette_a != nullptr);
    REQUIRE(palette_b != nullptr);
    REQUIRE(palette_a->skinning_matrix_count > 1);
    REQUIRE(palette_b->skinning_matrix_count > 1);
    INFO("packet time " << packet->time << " lag " << packet->lag
         << " start " << anim_a->start_time << " / " << anim_b->start_time
         << " matrix " << palette_a->skinning_matrices[1][3][1]
         << " / " << palette_b->skinning_matrices[1][3][1]);
    CHECK_FALSE(Near(palette_a->skinning_matrices[1], palette_b->skinning_matrices[1]));
    REQUIRE(authored.Unload());
    fixture.Advance();
    authored.Update();
    CHECK(authored.GetState() == scene::SceneInstanceState::Empty);
    CHECK(geometry_manager.TryGet(handle) == nullptr);
    CHECK(entities.GetEntityCount() == baseline);
    CHECK(packet->removed_geometries->GetSize() == 3);
  }

  {
    packet->added_geometries->Clear();
    packet->removed_geometries->Clear();
    packet->added_lights->Clear();
    packet->removed_lights->Clear();
    scene::SceneInstance authored{};
    const auto id{resource::GenerateResourceIdFromPath<resource::SceneResource>(
        COMET_CTSTRING_VIEW("prefab_scene.cscene"))};
    REQUIRE(authored.Instantiate(id));
    fixture.Advance();
    authored.Update();
    REQUIRE(authored.GetState() == scene::SceneInstanceState::Loaded);
    const auto rig_a{authored.GetEntity({0x8383f0d516784617ULL,
                                        0x5aa230789854ef81ULL})};
    const auto mesh_a{authored.GetEntity({0xea58f537d034e92bULL,
                                         0x4b8eb5f01a27e3a0ULL})};
    const auto rig_b{authored.GetEntity({0x71573993c0caac85ULL,
                                        0x22000c0c1697779cULL})};
    const auto mesh_b{authored.GetEntity({0, 0x103})};
    const auto* a{entities.GetComponent<geometry::MeshComponent>(mesh_a)};
    const auto* b{entities.GetComponent<geometry::MeshComponent>(mesh_b)};
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    CHECK(a->model_entity_id == rig_a);
    CHECK(b->model_entity_id == rig_b);
    const auto handle{a->mesh_handle};
    CHECK(b->mesh_handle == handle);
    REQUIRE(geometry_manager.TryGet(handle) != nullptr);
    CHECK(geometry_manager.TryGet(handle)->ref_count.load() == 2);
    const auto* anim_a{entities.GetComponent<animation::AnimationComponent>(rig_a)};
    const auto* anim_b{entities.GetComponent<animation::AnimationComponent>(rig_b)};
    REQUIRE(anim_a != nullptr);
    REQUIRE(anim_b != nullptr);
    CHECK(anim_a->clip_handle == anim_b->clip_handle);
    CHECK(anim_a->speed == 3.0f);
    CHECK(anim_b->speed == 2.0f);
    packet->time += 0.125;
    animation::AnimationManager::Get().Update(packet);
    REQUIRE(packet->skinning_bindings->GetSize() == 2);
    auto& lights{light::LightManager::Get()};
    lights.Update(packet);
    REQUIRE(packet->added_lights->GetSize() == 2);
    CHECK(entities.GetEntityCount() == baseline + 9);
    REQUIRE(authored.Unload());
    fixture.Advance();
    authored.Update();
    CHECK(authored.GetState() == scene::SceneInstanceState::Empty);
    lights.Update(packet);
    CHECK(packet->removed_lights->GetSize() == 2);
    CHECK(packet->removed_geometries->GetSize() == 2);
    CHECK(geometry_manager.TryGet(handle) == nullptr);
    CHECK(entities.GetEntityCount() == baseline);
  }

  {
    // Reuse the initialized managers, which do not support reinitialization.
    packet->added_geometries->Clear();
    packet->removed_geometries->Clear();
    const auto path{COMET_CTSTRING_VIEW("transformed_rig.gltf")};
    fixture.skeletal_root = factory->GenerateSkeletal(path);
    REQUIRE(fixture.skeletal_root != entity::kInvalidEntityId);
    fixture.Advance();
    REQUIRE(packet->added_geometries->GetSize() == 1);
    const auto& mesh{packet->added_geometries->Get(0)};
    // The GLTF source node has translation, rotation and scale, but those
    // are not applied again to its model-space skinning result.
    CHECK(Near(mesh.transform, math::Mat4{1.0f}));
    const auto* node_transform{entities.GetComponent<transform::TransformComponent>(
        entities.GetParentId(mesh.entity_id))};
    REQUIRE(node_transform != nullptr);
    CHECK_FALSE(Near(node_transform->global, math::Mat4{1.0f}));

    auto& animation_manager{animation::AnimationManager::Get()};
    animation_manager.Update(packet);
    animation_manager.Play(fixture.skeletal_root,
        animation::GenerateQualifiedAnimationClipId(path, "MoveJoint"), 1.0f, false);
    animation_manager.Update(packet);
    REQUIRE(packet->matrix_palettes->GetSize() == 1);
    const auto& bind{packet->matrix_palettes->Get(0)};
    REQUIRE(bind.skinning_matrix_count == 3);
    const math::Vec4 point{1.0f, .0f, .0f, 1.0f};
    const auto rest{mesh.transform * bind.skinning_matrices[1] * point};
    // Animation pose compression quantizes translation by approximately 1.5 cm.
    CHECK(std::abs(rest.x - 1.0f) < .04f);
    CHECK(std::abs(rest.y) < .04f);
    CHECK(std::abs(rest.z) < .04f);

    packet->time += .5;
    animation_manager.Update(packet);
    const auto& animated{packet->matrix_palettes->Get(0)};
    const auto moved{mesh.transform * animated.skinning_matrices[1] * point};
    // Joint translation +Y becomes -X under Rz(90) and root scale 2.
    CHECK(std::abs(moved.x) < .04f);
    CHECK(std::abs(moved.y) < .04f);
    CHECK(std::abs(moved.z) < .04f);
    factory->DestroySkeletalImmediate(fixture.skeletal_root);
    fixture.skeletal_root = entity::kInvalidEntityId;
    fixture.Advance();
    CHECK(entities.GetEntityCount() == baseline);
  }
}
