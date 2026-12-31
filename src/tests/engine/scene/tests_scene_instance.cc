// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "tests_pch.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cmath>
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/runtime/scene/scene_instance.h"
#include "comet/core/fiber/fiber_context.h"
#include "comet/core/file_system/file_system.h"
#include "comet/core/math/geometry.h"
#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/runtime/animation/animation_manager.h"
#include "comet/runtime/conf/conf_manager.h"
#include "comet/runtime/conf/config_keys.h"
#include "comet/runtime/continuation/continuation_manager.h"
#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/light/light_manager.h"
#include "comet/runtime/camera/camera_manager.h"
#include "comet/runtime/geometry/geometry_manager.h"
#include "comet/runtime/resource/resource_manager.h"
#include "comet/runtime/scene/scene_manager.h"

namespace {
using namespace comet;

struct SceneFixture {
  memory::SystemAllocator allocator{};
  TString directory{COMET_TCHAR("comettests_scene_lifecycle_resources")};
  TString saved_path{conf::ConfManager::Get().GetTStr(conf::kResourceRootPath)};
  scene::SceneInstance instance{};
  resource::SceneResourceId scene_id{12345};
  resource::SceneResourceId missing_dependency_id{12346};
  resource::StaticModelResourceId model_id{12347};
  resource::SceneResourceId wrong_id{12348};
  resource::StaticModelResourceId second_model_id{12349};
  resource::StaticModelResourceId third_model_id{12350};
  resource::SkeletonResourceId skeleton_id{12351};
  animation::AnimationClipId clip_id{12352};
  resource::SkeletalModelResourceId skin_model_id{12353};
  entity::EntityId external_entity{entity::kInvalidEntityId};

  SceneFixture() {
    conf::ConfManager::Get().SetTStr(conf::kResourceRootPath, directory.GetCTStr());
    resource::ResourceManager::Get().Initialize();
    geometry::GeometryManager::Get().Initialize();
    ContinuationManager::Get().Initialize();
    frame::FrameManager::Get().Initialize();
    camera::CameraManager::Get().Initialize();
    light::LightManager::Get().Initialize();
  }

  TString Path(resource::RawResourceId id) const {
    return resource::internal::GenerateResourceAbsPath(directory, id);
  }

  template <typename Model>
  void PopulateModel(Model& model, typename Model::Id id, geometry::MeshType type) {
    using namespace resource;
    model.id = GetRaw(id);
    model.type_id = Model::kResourceTypeId;
    model.meshes = decltype(model.meshes){&allocator};
    model.nodes = Array<ModelNode>{&allocator};
    model.mesh_references = Array<ModelMeshReference>{&allocator};
    for (u32 i{1}; i <= 2; ++i) {
      auto& mesh{model.meshes.EmplaceLast()};
      mesh.resource_id = model.id;
      mesh.internal_id = i;
      auto& node{model.nodes.EmplaceLast()};
      node.parent_index = i == 1 ? kInvalidModelNodeIndex : i - 2;
      model.mesh_references.PushLast(ModelMeshReference{
          i - 1, i - 1, MaterialResourceId{54320 + i}});
      mesh.type = type;
      mesh.indices = Array<geometry::Index>{&allocator};
      mesh.vertices = Array<geometry::SkinnedVertex>{&allocator};
      mesh.vertices.Resize(3);
      for (geometry::Index j{0}; j < 3; ++j) mesh.indices.PushLast(j);
    }
  }

  void SaveModel(resource::StaticModelResourceId id) {
    using namespace resource;
    StaticModelResource model{};
    PopulateModel(model, id, geometry::MeshType::Static);
    REQUIRE(SaveResourceFile(Path(model.id),
                             PackStaticModelResource(model, CompressionMode::None,
                                                     &allocator)));
  }

  void SaveSkinModel() {
    using namespace resource;
    SkeletalModelResource model{};
    PopulateModel(model, skin_model_id, geometry::MeshType::Skinned);
    model.meshes[1].type = geometry::MeshType::Static;
    model.skeleton_id = GetRaw(skeleton_id);
    REQUIRE(SaveResourceFile(Path(model.id),
                             PackSkeletalModelResource(
                                 model, CompressionMode::Lz4, &allocator)));
  }

  void Advance() {
    entity::EntityManager::Get().Flush();
    ContinuationManager::Get().Poll(ContinuationPhase::AfterEndFrame);
    instance.Update();
  }

  ~SceneFixture() {
    if (instance.GetState() == scene::SceneInstanceState::Loading) Advance();
    if (instance.GetState() == scene::SceneInstanceState::Loaded) {
      (void)instance.Unload();
      Advance();
    }
    auto& entities{entity::EntityManager::Get()};
    if (entities.IsEntity(external_entity)) {
      entities.Destroy(external_entity);
      entities.Flush();
    }
    instance.ResetForShutdown();
    light::LightManager::Get().Shutdown();
    camera::CameraManager::Get().Shutdown();
    frame::FrameManager::Get().Shutdown();
    ContinuationManager::Get().Shutdown();
    geometry::GeometryManager::Get().Shutdown();
    resource::ResourceManager::Get().Shutdown();
    conf::ConfManager::Get().SetTStr(conf::kResourceRootPath, saved_path.GetCTStr());
    Remove(Path(resource::GetRaw(scene_id)));
    Remove(Path(resource::GetRaw(missing_dependency_id)));
    Remove(Path(resource::GetRaw(model_id)));
    Remove(Path(resource::GetRaw(wrong_id)));
    Remove(Path(resource::GetRaw(second_model_id)));
    Remove(Path(resource::GetRaw(third_model_id)));
    Remove(Path(resource::GetRaw(skeleton_id)));
    Remove(Path(resource::GetRaw(clip_id)));
    Remove(Path(resource::GetRaw(skin_model_id)));
    Remove(directory);
  }
};

void CheckBatchedScene(SceneFixture& fixture) {
  using namespace resource;
  auto& entities{entity::EntityManager::Get()};
  auto& scenes{scene::SceneManager::Get()};
  const auto& instance{scenes.GetSceneInstance()};
  auto& allocator{fixture.allocator};
  const auto baseline{entities.GetEntityCount()};
  const StaticModelResourceId models[]{fixture.model_id, fixture.second_model_id,
                                       fixture.third_model_id};
  fixture.SaveModel(fixture.second_model_id);
  fixture.SaveModel(fixture.third_model_id);
  fixture.SaveSkinModel();

  SkeletonResource skeleton{};
  skeleton.id = GetRaw(fixture.skeleton_id);
  skeleton.type_id = SkeletonResource::kResourceTypeId;
  skeleton.skeleton.id = skeleton.id;
  skeleton.skeleton.joints = Array<geometry::SkeletonJoint>{&allocator};
  skeleton.skeleton.joints.EmplaceLast();
  REQUIRE(SaveResourceFile(fixture.Path(skeleton.id),
                           PackSkeletonResource(skeleton, CompressionMode::Lz4,
                                                &allocator)));

  SceneResource cooked{};
  cooked.id = GetRaw(fixture.missing_dependency_id);
  cooked.type_id = SceneResource::kResourceTypeId;
  cooked.entities = Array<SceneResourceEntity>{&allocator};
  cooked.meshes = Array<SceneResourceMesh>{&allocator};
  cooked.skeletons = Array<SceneResourceSkeleton>{&allocator};
  cooked.skinned_meshes = Array<SceneResourceSkinnedMesh>{&allocator};
  cooked.animations = Array<SceneResourceAnimation>{&allocator};
  // Several batches, with a partial final batch and shared dependencies.
  constexpr u32 kMeshCount{135};
  for (u32 i{0}; i < kMeshCount; ++i) {
    cooked.entities.EmplaceLast().id = {2, i + 1};
    cooked.meshes.PushLast(SceneResourceMesh{i, models[i % 3], 1});
  }
  for (u32 i{0}; i < 2; ++i) {
    cooked.entities.EmplaceLast().id = {3, i + 1};
    cooked.skeletons.PushLast(
        SceneResourceSkeleton{kMeshCount + i, fixture.skeleton_id});
    cooked.animations.PushLast(SceneResourceAnimation{
        kMeshCount + i, fixture.clip_id, i ? 2.0f : 1.0f});
  }

  constexpr u32 kSkinCount{65};
  for (u32 i{0}; i < kSkinCount; ++i) {
    cooked.entities.EmplaceLast().id = {4, i + 1};
    cooked.skinned_meshes.PushLast(SceneResourceSkinnedMesh{
        kMeshCount + 2 + i, fixture.skin_model_id, 1, kMeshCount + i % 2});
  }

  cooked.entities.EmplaceLast().id = {5, 1};
  cooked.meshes.PushLast(SceneResourceMesh{
      kMeshCount + 2 + kSkinCount, {}, 2, fixture.skin_model_id});

  const auto save = [&] {
    REQUIRE(SaveResourceFile(fixture.Path(cooked.id),
                             PackSceneResource(cooked, &allocator)));
  };
  const auto reject = [&] {
    CHECK_FALSE(scenes.PrepareSceneResource(fixture.missing_dependency_id));
    CHECK_FALSE(scenes.HasPreparedScene());
    CHECK(instance.CanInstantiate());
    CHECK_FALSE(entities.HasPendingStructuralChanges());
    CHECK(entities.GetEntityCount() == baseline);
  };
  // Fail while loading dependencies, then during mesh resolution.
  Remove(fixture.Path(GetRaw(fixture.clip_id)));
  save();
  reject();
  AnimationClipResource clip{};
  clip.id = GetRaw(fixture.clip_id);
  clip.type_id = AnimationClipResource::kResourceTypeId;
  clip.clip.id = fixture.clip_id;
  clip.clip.frame_count = 1;
  clip.clip.frames_per_second = 30;
  clip.clip.samples = Array<animation::CompressedAnimationSample>{&allocator};
  auto& sample{clip.clip.samples.EmplaceLast()};
  sample.joint_poses = Array<animation::CompressedJointPose>{&allocator};
  sample.joint_poses.EmplaceLast();
  REQUIRE(SaveResourceFile(fixture.Path(clip.id),
                           PackAnimationClipResource(clip, CompressionMode::Lz4,
                                                     &allocator)));
  cooked.meshes[kMeshCount - 1].mesh_id = 999;
  save();
  reject();

  cooked.meshes[kMeshCount - 1].mesh_id = 1;
  save();
  REQUIRE(scenes.PrepareSceneResource(fixture.missing_dependency_id));
  CHECK_FALSE(entities.HasPendingStructuralChanges());
  fixture.Advance();
  scenes.Update();

  auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
  const auto previous_time{packet->time};
  packet->time += 12.0;
  const auto published_at{packet->time + packet->lag};
  REQUIRE(scenes.PublishPreparedScene());
  packet->time = previous_time;
  fixture.Advance();
  scenes.Update();
  REQUIRE(instance.GetState() == scene::SceneInstanceState::Loaded);
  const auto& geometry_manager{geometry::GeometryManager::Get()};
  geometry::MeshHandle handles[3]{};
  for (u32 i{0}; i < kMeshCount; ++i) {
    const auto* mesh{entities.GetComponent<geometry::MeshComponent>(
        instance.GetEntity({2, i + 1}))};
    REQUIRE(mesh != nullptr);
    if (i < 3) handles[i] = mesh->mesh_handle;
    CHECK(mesh->mesh_handle == handles[i % 3]);
  }
  for (const auto handle : handles)
    CHECK(geometry_manager.Get(handle)->ref_count.load() == kMeshCount / 3);

  const auto rigid_id{instance.GetEntity({5, 1})};
  const auto* rigid{entities.GetComponent<geometry::MeshComponent>(rigid_id)};
  REQUIRE(rigid != nullptr);
  CHECK(rigid->model_entity_id == rigid_id);
  const auto rigid_handle{rigid->mesh_handle};
  CHECK(geometry_manager.Get(rigid_handle)->type == geometry::MeshType::Static);

  const auto first{instance.GetEntity({3, 1})};
  const auto second{instance.GetEntity({3, 2})};
  geometry::MeshHandle shared_skin{};
  for (u32 i{0}; i < kSkinCount; ++i) {
    const auto* skin{entities.GetComponent<geometry::MeshComponent>(
        instance.GetEntity({4, i + 1}))};
    REQUIRE(skin != nullptr);
    if (!i) shared_skin = skin->mesh_handle;
    CHECK(skin->mesh_handle == shared_skin);
    CHECK(skin->model_entity_id == (i % 2 ? second : first));
  }
  CHECK(geometry_manager.Get(shared_skin)->ref_count.load() == kSkinCount);
  const auto* a{entities.GetComponent<animation::AnimationComponent>(first)};
  const auto* b{entities.GetComponent<animation::AnimationComponent>(second)};
  REQUIRE(a != nullptr);
  REQUIRE(b != nullptr);
  REQUIRE(a->clip_handle);
  CHECK(a->clip_handle == b->clip_handle);
  CHECK(a->start_time == published_at);
  CHECK(b->start_time == published_at);
  CHECK(a->speed == 1.0f);
  CHECK(b->speed == 2.0f);
  const auto clip_handle{a->clip_handle};
  const auto* rig{entities.GetComponent<geometry::SkeletonComponent>(first)};
  REQUIRE(rig != nullptr);
  const auto skeleton_handle{rig->resource_handle};
  auto& resources{ResourceManager::Get()};
  for (u32 i{0}; i < kSkinCount; i += 2)
    entities.Destroy(instance.GetEntity({4, i + 1}));
  entities.Destroy(first);
  fixture.Advance();
  CHECK(geometry_manager.Get(shared_skin)->ref_count.load() == kSkinCount / 2);
  CHECK(resources.GetSkeletons()->Get(skeleton_handle) != nullptr);
  CHECK(resources.GetAnimationClips()->Get(clip_handle) != nullptr);
  REQUIRE(scenes.UnloadSceneResource());
  fixture.Advance();
  scenes.Update();
  CHECK(geometry_manager.TryGet(shared_skin) == nullptr);
  CHECK(geometry_manager.TryGet(rigid_handle) == nullptr);
  CHECK(resources.GetSkeletons()->Get(skeleton_handle) == nullptr);
  CHECK(resources.GetAnimationClips()->Get(clip_handle) == nullptr);
  for (const auto handle : handles)
    CHECK(geometry_manager.TryGet(handle) == nullptr);
  CHECK(entities.GetEntityCount() == baseline);
}
}  // namespace

TEST_CASE("Cooked scenes own entities, retain resources and preserve authored transforms",
          "[comet][scene][runtime]") {
  using namespace comet;
  using namespace resource;
  using namespace scene;

  SceneInstance offline{};
  CHECK_FALSE(offline.CanInstantiate());
  CHECK_FALSE(offline.Instantiate(SceneResourceId{12345}));

  SceneFixture fixture{};
  CHECK(fixture.instance.CanInstantiate());
  CHECK_FALSE(fixture.instance.Instantiate(SceneResourceId{}));
  auto& manager{entity::EntityManager::Get()};
  auto* models{ResourceManager::Get().GetStaticModels()};

  fixture.SaveModel(fixture.model_id);

  SceneResource cooked{};
  cooked.id = GetRaw(fixture.scene_id);
  cooked.type_id = SceneResource::kResourceTypeId;
  cooked.entities = Array<SceneResourceEntity>{&fixture.allocator};
  constexpr SceneEntityId kRoot{1, 1};
  constexpr SceneEntityId kChild{1, 2};
  constexpr SceneEntityId kGrandchild{1, 3};
  constexpr SceneEntityId kIndependent{1, 4};
  auto& root{cooked.entities.EmplaceLast()};
  root.id = kRoot;
  root.transform.position = math::Vec3{2.0f, 0.0f, 0.0f};
  const math::Quat root_rotation{0.70710678f, 0.0f, 0.0f, 0.70710678f};
  root.transform.rotation = root_rotation;
  auto& child{cooked.entities.EmplaceLast()};
  child.id = kChild;
  child.parent_index = 0;
  cooked.static_models = Array<SceneResourceStaticModel>{&fixture.allocator};
  cooked.static_models.PushLast(SceneResourceStaticModel{1, fixture.model_id});
  child.transform.position = math::Vec3{3.0f, 0.0f, 0.0f};
  auto& grandchild{cooked.entities.EmplaceLast()};
  grandchild.id = kGrandchild;
  grandchild.parent_index = 1;
  cooked.meshes = Array<SceneResourceMesh>{&fixture.allocator};
  cooked.meshes.PushLast(SceneResourceMesh{2, fixture.model_id, 1});
  auto& independent{cooked.entities.EmplaceLast()};
  independent.id = kIndependent;
  cooked.meshes.PushLast(SceneResourceMesh{3, fixture.model_id, 1});
  cooked.lights = Array<SceneResourceLight>{&fixture.allocator};
  auto& authored_light{cooked.lights.EmplaceLast()};
  authored_light.entity_index = 1;
  authored_light.data.type = light::LightType::Spot;
  authored_light.data.inner_angle = 0.3f;
  authored_light.data.outer_angle = 0.4f;
  authored_light.data.intensity = 6.0f;
  cooked.cameras = Array<SceneResourceCamera>{&fixture.allocator};
  auto& authored_camera{cooked.cameras.EmplaceLast()};
  authored_camera.entity_index = 2;
  authored_camera.data.is_main = true;
  authored_camera.data.fov = 60.0f;
  authored_camera.data.far_plane = 500.0f;
  auto& camera_manager{camera::CameraManager::Get()};
  auto& light_manager{light::LightManager::Get()};
  const auto default_camera{camera_manager.GetMainCamera()};
  camera_manager.SetSize(default_camera, 1280, 720);
  REQUIRE(SaveResourceFile(fixture.Path(cooked.id),
                           PackSceneResource(cooked, &fixture.allocator)));
  REQUIRE(SaveResourceFile(fixture.Path(GetRaw(fixture.wrong_id)),
                           PackSceneResource(cooked, &fixture.allocator)));
  auto* scenes{ResourceManager::Get().GetScenes()};
  CHECK_FALSE(scenes->Load(fixture.wrong_id));
  CHECK_FALSE(scenes->Load(fixture.wrong_id));
  // A rejected load must not leave a cached failure or a loading state.
  cooked.id = GetRaw(fixture.wrong_id);
  REQUIRE(SaveResourceFile(fixture.Path(cooked.id),
                           PackSceneResource(cooked, &fixture.allocator)));
  const auto repaired{scenes->Load(fixture.wrong_id)};
  REQUIRE(repaired);
  REQUIRE(scenes->Get(repaired) != nullptr);
  CHECK(scenes->Get(repaired)->GetId() == fixture.wrong_id);
  scenes->Unload(repaired);
  cooked.id = GetRaw(fixture.scene_id);
  const auto first{scenes->Load(fixture.scene_id)};
  const auto second{scenes->Load(fixture.scene_id)};
  REQUIRE(first);
  REQUIRE(second);
  CHECK(scenes->Get(first) == scenes->Get(second));
  scenes->Unload(first);
  CHECK(scenes->Get(second) != nullptr);
  scenes->Unload(second);
  cooked.id = GetRaw(fixture.missing_dependency_id);
  cooked.meshes[0].model_id = StaticModelResourceId{987654};
  REQUIRE(SaveResourceFile(fixture.Path(cooked.id),
                           PackSceneResource(cooked, &fixture.allocator)));

  // An unrelated manual reference survives both failed and successful loads.
  const auto external_handle{models->Load(fixture.model_id)};
  REQUIRE(external_handle);
  fixture.external_entity = manager.Generate();
  const auto external_entity{fixture.external_entity};
  manager.Flush();
  CHECK_FALSE(fixture.instance.Instantiate(fixture.missing_dependency_id));
  CHECK(fixture.instance.GetState() == SceneInstanceState::Empty);
  CHECK_FALSE(manager.HasPendingStructuralChanges());
  CHECK(manager.IsEntity(external_entity));
  cooked.meshes[0].model_id = fixture.model_id;
  cooked.meshes[0].mesh_id = 999;
  REQUIRE(SaveResourceFile(fixture.Path(cooked.id),
                           PackSceneResource(cooked, &fixture.allocator)));
  CHECK_FALSE(fixture.instance.Instantiate(fixture.missing_dependency_id));
  CHECK(fixture.instance.GetState() == SceneInstanceState::Empty);
  CHECK_FALSE(manager.HasPendingStructuralChanges());

  for (usize iteration{0}; iteration < 2; ++iteration) {
    REQUIRE(fixture.instance.Instantiate(fixture.scene_id));
    CHECK(fixture.instance.GetState() == SceneInstanceState::Loading);
    CHECK(fixture.instance.Spawn() == entity::kInvalidEntityId);
    CHECK_FALSE(fixture.instance.CanInstantiate());
    CHECK_FALSE(fixture.instance.Instantiate(fixture.scene_id));
    CHECK_FALSE(fixture.instance.Unload());
    fixture.Advance();
    REQUIRE(fixture.instance.GetState() == SceneInstanceState::Loaded);
    CHECK_FALSE(fixture.instance.CanInstantiate());
    const auto root_id{fixture.instance.GetEntity(kRoot)};
    const auto child_id{fixture.instance.GetEntity(kChild)};
    const auto grandchild_id{fixture.instance.GetEntity(kGrandchild)};
    const auto independent_id{fixture.instance.GetEntity(kIndependent)};
    CHECK(fixture.instance.Owns(root_id));
    CHECK(fixture.instance.Owns(child_id));
    CHECK_FALSE(fixture.instance.Owns(external_entity));
    CHECK_FALSE(manager.AddParent(external_entity, root_id));
    CHECK_FALSE(manager.AddChildComponents(independent_id, external_entity));
    REQUIRE(manager.IsEntity(root_id));
    REQUIRE(manager.IsEntity(child_id));
    REQUIRE(manager.IsEntity(grandchild_id));
    REQUIRE(manager.IsEntity(independent_id));
    const auto* standalone_mesh{
        manager.GetComponent<geometry::MeshComponent>(grandchild_id)};
    const auto* independent_mesh{
        manager.GetComponent<geometry::MeshComponent>(independent_id)};
    REQUIRE(standalone_mesh != nullptr);
    REQUIRE(independent_mesh != nullptr);
    const auto shared_handle{standalone_mesh->mesh_handle};
    REQUIRE(shared_handle);
    CHECK(independent_mesh->mesh_handle == shared_handle);
    CHECK(standalone_mesh->material_resource_id == MaterialResourceId{54321});
    CHECK(manager.GetComponent<geometry::StaticModelComponent>(grandchild_id) == nullptr);
    CHECK(manager.GetComponent<geometry::ModelNodeComponent>(grandchild_id) == nullptr);
    CHECK(manager.GetComponent<transform::TransformRootComponent>(grandchild_id) == nullptr);
    CHECK(manager.GetComponent<transform::TransformRootComponent>(independent_id) != nullptr);
    const auto& geometry_manager{geometry::GeometryManager::Get()};
    CHECK(geometry_manager.Get(shared_handle)->ref_count.load() == 3);
    const auto* transform{
        manager.GetComponent<transform::TransformComponent>(child_id)};
    REQUIRE(transform != nullptr);
    CHECK(transform->parent_entity_id == root_id);
    CHECK(transform->root_entity_id == root_id);
    const auto expected_global{
        math::ComposeTransform(math::Vec3{2.0f, 0.0f, 0.0f}, root_rotation,
                               math::Vec3{1.0f}) *
        math::ToTranslateMatrix(math::Vec3{3.0f, 0.0f, 0.0f})};
    CHECK(transform->global == expected_global);
    const auto camera_handle{fixture.instance.GetCamera(kGrandchild)};
    const auto light_handle{fixture.instance.GetLight(kChild)};
    REQUIRE(camera_handle);
    REQUIRE(light_handle);
    CHECK(camera_manager.GetMainCamera() == camera_handle);
    CHECK(camera_manager.GetWidth(camera_handle) == 1280);
    CHECK(camera_manager.GetFov(camera_handle) == 60.0f);
    CHECK(camera_manager.GetFarPlane(camera_handle) == 500.0f);
    // The parent rotates +X to +Y; extracting the inverse quaternion would
    // instead point the camera right towards -Y.
    const auto right{camera_manager.GetRotation(camera_handle) *
                     math::Vec3{1.0f, .0f, .0f}};
    CHECK(std::abs(right.x) < .0001f);
    CHECK(std::abs(right.y - 1.0f) < .0001f);
    CHECK(std::abs(right.z) < .0001f);
    CHECK(camera_manager.GetPosition(camera_handle) == math::Vec3{expected_global[3]});
    camera_manager.Move(camera_handle, {1.0f, 0.0f, 0.0f});
    camera_manager.Reset(camera_handle);
    CHECK(camera_manager.GetPosition(camera_handle) == math::Vec3{expected_global[3]});
    auto* light_packet{frame::FrameManager::Get().GetLogicFramePacket()};
    light_packet->added_lights->Clear();
    light_packet->removed_lights->Clear();
    light_manager.Update(light_packet);
    REQUIRE(light_packet->added_lights->GetSize() == 1);
    const auto& added_light{light_packet->added_lights->Get(0)};
    CHECK(added_light.light_handle == light_handle);
    CHECK(added_light.props.position == math::Vec3{expected_global[3]});
    CHECK(added_light.props.type == light::LightType::Spot);
    CHECK(added_light.props.intensity == 6.0f);

    CHECK(manager.GetComponent<transform::TransformRootComponent>(child_id) == nullptr);
    auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
    REQUIRE(packet->added_geometries->GetSize() == 4);
    for (const auto& geometry : *packet->added_geometries) {
      CHECK((geometry.model_entity_id == child_id ||
             geometry.model_entity_id == grandchild_id ||
             geometry.model_entity_id == independent_id));
      if (geometry.model_entity_id == independent_id) {
        CHECK(geometry.entity_id == independent_id);
        CHECK(geometry.transform == math::Mat4{1.0f});
      } else {
        CHECK(geometry.transform == transform->global);
      }
      if (geometry.material_resource_id == MaterialResourceId{54321}) {
        CHECK(geometry.mesh_handle == shared_handle);
      }
    }

    if (iteration == 1) {
      // Direct ECS destruction must retire owned objects exactly once.
      manager.Destroy(grandchild_id);
      fixture.Advance();
      CHECK_FALSE(camera_manager.IsAlive(camera_handle));
      CHECK_FALSE(fixture.instance.GetCamera(kGrandchild));
      CHECK(fixture.instance.GetEntity(kGrandchild) == entity::kInvalidEntityId);
      CHECK(geometry_manager.Get(shared_handle)->ref_count.load() == 2);
      manager.RemoveComponents<geometry::MeshComponent>(independent_id);
      fixture.Advance();
      CHECK(manager.IsEntity(independent_id));
      CHECK(geometry_manager.Get(shared_handle)->ref_count.load() == 1);
    }
    // A projectile need not be parented to share the scene lifetime.
    const auto projectile{fixture.instance.Spawn()};
    const auto parent{fixture.instance.Spawn()};
    const auto child{fixture.instance.Spawn()};
    REQUIRE(fixture.instance.Owns(projectile));
    REQUIRE(manager.AddParent(child, parent));
    CHECK_FALSE(fixture.instance.Despawn(external_entity));
    REQUIRE(fixture.instance.Despawn(parent));
    CHECK_FALSE(fixture.instance.Despawn(parent));
    CHECK_FALSE(fixture.instance.Owns(child));
    fixture.Advance();
    CHECK_FALSE(manager.IsEntity(parent));
    CHECK_FALSE(manager.IsEntity(child));
    CHECK(manager.IsEntity(projectile));

    const auto pending{fixture.instance.Spawn()};
    REQUIRE(manager.AddParent(pending, root_id));
    REQUIRE(fixture.instance.Unload());
    CHECK(fixture.instance.Spawn() == entity::kInvalidEntityId);
    CHECK(fixture.instance.GetState() == SceneInstanceState::Unloading);
    CHECK_FALSE(fixture.instance.CanInstantiate());
    CHECK_FALSE(fixture.instance.Unload());
    CHECK(fixture.instance.GetEntity(kChild) == entity::kInvalidEntityId);
    fixture.Advance();
    REQUIRE(packet->removed_geometries->GetSize() == 4);
    CHECK_FALSE(camera_manager.IsAlive(camera_handle));
    CHECK(camera_manager.GetMainCamera() == default_camera);
    CHECK(camera_manager.GetWidth(default_camera) == 1280);
    light_manager.Update(light_packet);
    REQUIRE(light_packet->removed_lights->GetSize() == 1);
    CHECK(light_packet->removed_lights->Get(0).light_handle == light_handle);

    CHECK(fixture.instance.GetState() == SceneInstanceState::Empty);
    CHECK(fixture.instance.CanInstantiate());
    CHECK_FALSE(manager.IsEntity(projectile));
    CHECK_FALSE(manager.IsEntity(pending));
    CHECK_FALSE(manager.IsEntity(root_id));
    CHECK_FALSE(manager.IsEntity(child_id));
    CHECK_FALSE(manager.IsEntity(grandchild_id));
    CHECK_FALSE(manager.IsEntity(independent_id));
    CHECK(geometry_manager.TryGet(shared_handle) == nullptr);
    CHECK(manager.IsEntity(external_entity));
    CHECK(models->Get(external_handle) != nullptr);
    packet->added_geometries->Clear();
    packet->removed_geometries->Clear();
  }
  // Loads of one slot return equal handles, but each transfers a distinct
  // reference. Keep an external owner to detect both early release and leaks.
  const auto acquire_model = [&] {
    auto model{geometry::GeometryManager::Get().GenerateStaticModelComponent(
        external_entity, fixture.model_id, ResourceLifeSpan::Manual)};
    REQUIRE(model.resource_handle == external_handle);
    manager.AddComponents(external_entity, entity::TransferComponent(model));
    CHECK_FALSE(model.resource_handle);
  };
  using Model = geometry::StaticModelComponent;
  acquire_model();
  manager.RemoveComponents<Model>(external_entity);
  manager.Flush();
  CHECK(manager.GetComponent<Model>(external_entity) == nullptr);

  acquire_model();
  acquire_model();
  manager.Flush();
  const auto* published{manager.GetComponent<Model>(external_entity)};
  REQUIRE(published != nullptr);
  const auto edit{*published};
  manager.AddComponents(external_entity, edit);
  manager.Flush();
  acquire_model();
  manager.AddComponents(external_entity, edit);
  manager.Flush();
  acquire_model();
  manager.Destroy(external_entity);
  manager.Flush();
  REQUIRE(models->Get(external_handle) != nullptr);
  models->Unload(external_handle);
  CHECK(models->Get(external_handle) == nullptr);
  fixture.external_entity = entity::kInvalidEntityId;

  // Reuse the initialized runtime managers: the engine does not currently
  // support repeated manager initialization in a single test process.
  Remove(fixture.Path(GetRaw(fixture.scene_id)));
  Remove(fixture.Path(GetRaw(fixture.model_id)));
  {
    fixture.scene_id = GenerateResourceIdFromPath<SceneResource>(
        COMET_CTSTRING_VIEW("scenes/fixture.cscene"));
    fixture.model_id = GenerateResourceIdFromPath<StaticModelResource>(
        COMET_CTSTRING_VIEW("models/fixture.gltf"));
    auto& entities{entity::EntityManager::Get()};
    auto& manager{SceneManager::Get()};
    struct ManagerScope {
      SceneManager& manager;
      SceneFixture& fixture;
      ~ManagerScope() {
        if (manager.GetSceneInstance().GetState() == SceneInstanceState::Loading) {
          fixture.Advance();
          manager.Update();
        }
        if (manager.GetSceneInstance().GetState() == SceneInstanceState::Loaded) {
          (void)manager.UnloadSceneResource();
        }
        if (manager.GetSceneInstance().GetState() == SceneInstanceState::Unloading) {
          fixture.Advance();
          manager.Update();
        }
        manager.Shutdown();
      }
    };
    manager.Initialize();
    const ManagerScope scope{manager, fixture};

    // The engine has no implicit startup scene.
    const auto baseline{entities.GetEntityCount()};
    manager.Update();
    CHECK(manager.GetSceneInstance().GetState() == SceneInstanceState::Empty);
    CHECK_FALSE(entities.HasPendingStructuralChanges());
    CHECK_FALSE(manager.PrepareSceneResource(fixture.scene_id));
    CHECK_FALSE(manager.HasPreparedScene());
    CHECK_FALSE(manager.LoadSceneResource(fixture.scene_id));
    manager.Update();
    CHECK(manager.GetSceneInstance().GetState() == SceneInstanceState::Empty);
    CHECK(entities.GetEntityCount() == baseline);
    CHECK_FALSE(entities.HasPendingStructuralChanges());

    fixture.SaveModel(fixture.model_id);
    SceneResource cooked{};
    cooked.id = GetRaw(fixture.scene_id);
    cooked.type_id = SceneResource::kResourceTypeId;
    cooked.entities = Array<SceneResourceEntity>{&fixture.allocator};
    cooked.meshes = Array<SceneResourceMesh>{&fixture.allocator};
    constexpr SceneEntityId kModelRoot{1, 1};
    auto& model{cooked.entities.EmplaceLast()};
    model.id = kModelRoot;
    model.transform.scale = math::Vec3{1.7f};
    for (u32 i{1}; i <= 2; ++i) {
      auto& mesh{cooked.entities.EmplaceLast()};
      mesh.id = {1, i + 1};
      mesh.parent_index = 0;
      cooked.meshes.PushLast(SceneResourceMesh{i, fixture.model_id, i});
    }
    REQUIRE(SaveResourceFile(fixture.Path(cooked.id),
                             PackSceneResource(cooked, &fixture.allocator)));

    // Even a valid scene needs an explicit client request.
    manager.Update();
    CHECK(manager.GetSceneInstance().GetState() == SceneInstanceState::Empty);
    const auto path{COMET_CTSTRING_VIEW("scenes/fixture.cscene")};
    CHECK_FALSE(manager.PublishPreparedScene());
    REQUIRE(manager.PrepareSceneResource(path));
    REQUIRE(manager.HasPreparedScene());
    CHECK_FALSE(manager.PrepareSceneResource(path));
    CHECK_FALSE(manager.LoadSceneResource(path));
    CHECK_FALSE(manager.SetComponentReadLimits({}));
    CHECK(manager.Spawn() == entity::kInvalidEntityId);
    CHECK_FALSE(entities.HasPendingStructuralChanges());

    // The prepared scene pins its resources across updates. Discarding it
    // releases those references without ever publishing an entity.
    const auto staged_model{models->Load(fixture.model_id)};
    REQUIRE(staged_model);
    models->Unload(staged_model);
    fixture.Advance();
    manager.Update();
    CHECK(models->Get(staged_model) != nullptr);
    CHECK(entities.GetEntityCount() == baseline);
    manager.DiscardPreparedScene();
    CHECK_FALSE(manager.HasPreparedScene());
    CHECK(models->Get(staged_model) == nullptr);
    CHECK_FALSE(entities.HasPendingStructuralChanges());

    REQUIRE(manager.PrepareSceneResource(fixture.scene_id));
    fixture.Advance();
    manager.Update();
    REQUIRE(manager.PublishPreparedScene());
    CHECK_FALSE(manager.HasPreparedScene());
    CHECK_FALSE(manager.PublishPreparedScene());
    CHECK_FALSE(manager.UnloadSceneResource());
    CHECK_FALSE(manager.LoadSceneResource(fixture.scene_id));
    fixture.Advance();
    manager.Update();
    REQUIRE(manager.GetSceneInstance().GetState() == SceneInstanceState::Loaded);
    const auto id{manager.GetSceneInstance().GetEntity(kModelRoot)};
    REQUIRE(entities.IsEntity(id));
    const auto* transform{
        entities.GetComponent<transform::TransformComponent>(id)};
    REQUIRE(transform != nullptr);
    const auto expected{math::ComposeTransform(
        math::Vec3{0.0f}, math::Quat{1.0f, 0.0f, 0.0f, 0.0f},
        math::Vec3{1.7f})};
    CHECK(transform->local == expected);
    CHECK(transform->global == expected);
    auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
    REQUIRE(packet->added_geometries->GetSize() == 2);
    for (const auto& geometry : *packet->added_geometries) {
      CHECK(geometry.model_entity_id == geometry.entity_id);
      CHECK(entities.GetParentId(geometry.entity_id) == id);
      CHECK(geometry.transform == expected);
    }

    const auto spawned{manager.Spawn()};
    REQUIRE(manager.GetSceneInstance().Owns(spawned));
    CHECK(manager.Despawn(spawned));
    REQUIRE(manager.UnloadSceneResource());
    fixture.Advance();
    REQUIRE(packet->removed_geometries->GetSize() == 2);
    manager.Update();
    CHECK(manager.GetSceneInstance().GetState() == SceneInstanceState::Empty);
    CHECK_FALSE(entities.IsEntity(id));
    CHECK(entities.GetEntityCount() == baseline);

    const auto wait_for_worker{[&](SceneLoadTicket ticket) {
      for (usize i{0}; i < 1000000; ++i) {
        fiber::Yield();
        manager.Update();
        const auto state{manager.GetLoadState(ticket)};
        if (state != SceneLoadState::Preparing &&
            state != SceneLoadState::Cancelling) {
          return state;
        }
      }
      return SceneLoadState::Invalid;
    }};

    const auto missing{manager.LoadSceneAsync(
        COMET_CTSTRING_VIEW("scenes/missing.cscene"))};
    REQUIRE(missing);
    REQUIRE(wait_for_worker(missing) == SceneLoadState::Failed);
    CHECK_FALSE(entities.HasPendingStructuralChanges());

    const auto early{manager.LoadSceneAsync(path)};
    REQUIRE(early);
    CHECK_FALSE(manager.LoadSceneAsync(path));
    CHECK_FALSE(manager.SetComponentReadLimits({}));
    CHECK_FALSE(manager.CancelSceneLoad(missing));
    REQUIRE(manager.CancelSceneLoad(early));
    CHECK_FALSE(manager.CancelSceneLoad(early));
    REQUIRE(wait_for_worker(early) == SceneLoadState::Cancelled);
    CHECK_FALSE(entities.HasPendingStructuralChanges());

    const auto late{manager.LoadSceneAsync(path)};
    REQUIRE(late);
    CHECK(manager.GetLoadState(early) == SceneLoadState::Invalid);
    REQUIRE(wait_for_worker(late) == SceneLoadState::Publishing);
    REQUIRE(manager.CancelSceneLoad(late));
    fixture.Advance();
    manager.Update();
    CHECK(manager.GetLoadState(late) == SceneLoadState::Cancelling);
    CHECK(manager.GetSceneInstance().GetState() == SceneInstanceState::Unloading);
    fixture.Advance();
    manager.Update();
    CHECK(manager.GetLoadState(late) == SceneLoadState::Cancelled);
    CHECK(entities.GetEntityCount() == baseline);

    const auto retry{manager.LoadSceneAsync(fixture.scene_id)};
    REQUIRE(retry);
    REQUIRE(wait_for_worker(retry) == SceneLoadState::Publishing);
    fixture.Advance();
    manager.Update();
    REQUIRE(manager.GetLoadState(retry) == SceneLoadState::Loaded);
    CHECK(entities.IsEntity(manager.GetSceneInstance().GetEntity(kModelRoot)));
    CHECK_FALSE(manager.CancelSceneLoad(retry));
    REQUIRE(manager.UnloadSceneResource());
    fixture.Advance();
    manager.Update();
    CHECK(entities.GetEntityCount() == baseline);
    packet->added_geometries->Clear();
    packet->removed_geometries->Clear();

    CheckBatchedScene(fixture);
    REQUIRE(manager.PrepareSceneResource(path));
    manager.PrepareShutdown();
    CHECK_FALSE(manager.HasPreparedScene());
    CHECK_FALSE(entities.HasPendingStructuralChanges());
  }
}
