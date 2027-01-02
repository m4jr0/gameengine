// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <limits>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/geometry.h"
#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/core/string/c_string.h"
#include "comet/data/light/light.h"
#include "comet/data/resource/model/mesh_subasset_id.h"
#include "comet/data/resource/prism/prism_resource.h"
#include "comet/data/resource/scene/scene_resource.h"
#include "comet/data/scene/scene_validation.h"

namespace comet {
namespace comettests {
namespace {
using namespace scene;
using namespace resource;

constexpr SceneResourceId kSceneId{123};
constexpr SceneEntityId kRoot{1, 1};
constexpr SceneEntityId kChild{1, 2};
constexpr SceneEntityId kGrandchild{1, 3};

SceneDocument MakeDocument(memory::Allocator* allocator) {
  auto document{GenerateSceneDocument(allocator)};
  auto& grandchild{document.entities.EmplaceLast()};
  grandchild.id = kGrandchild;
  grandchild.parent_id = kChild;
  auto& child{document.entities.EmplaceLast()};
  child.id = kChild;
  child.parent_id = kRoot;
  document.entities.EmplaceLast().id = kRoot;
  auto& transform{document.transforms.EmplaceLast()};
  transform.entity_id = kChild;
  transform.data.position = math::Vec3{1.0f, 2.0f, 3.0f};
  transform.data.rotation = math::Quat{0.0f, 0.0f, 1.0f, 0.0f};
  transform.data.scale = math::Vec3{2.0f, 3.0f, 4.0f};
  auto& model{document.static_models.EmplaceLast()};
  model.entity_id = kGrandchild;
  model.data.asset_path.path = TString::WithAllocator(allocator);
  model.data.asset_path.path = COMET_TCHAR("models/box.obj");
  auto& mesh{document.meshes.EmplaceLast()};
  mesh.entity_id = kChild;
  mesh.data.asset_path.path = TString::WithAllocator(allocator);
  mesh.data.asset_path.path = COMET_TCHAR("models/box.obj");
  mesh.data.mesh_id = 7;
  return document;
}
}  // namespace

TEST_CASE(
    "Scene cooking resolves hierarchy and persistent model IDs",
    "[comet][scene][resource]") {
  memory::SystemAllocator allocator{};
  const auto document{MakeDocument(&allocator)};
  SceneResource cooked{};
  REQUIRE(CookSceneResource(document, kSceneId, &allocator, cooked));
  REQUIRE(cooked.entities.GetSize() == 3);
  CHECK(cooked.GetId() == kSceneId);
  CHECK(cooked.entities[0].id == kRoot);
  CHECK(cooked.entities[0].parent_index == kSceneRootIndex);
  CHECK(cooked.entities[0].transform.position == math::Vec3{0.0f});
  CHECK(cooked.entities[1].id == kChild);
  CHECK(cooked.entities[1].parent_index == 0);
  CHECK(
      cooked.entities[1].transform.position ==
      document.transforms[0].data.position);
  CHECK(
      cooked.entities[1].transform.rotation ==
      document.transforms[0].data.rotation);
  CHECK(
      cooked.entities[1].transform.scale == document.transforms[0].data.scale);
  CHECK(cooked.entities[2].id == kGrandchild);
  CHECK(cooked.entities[2].parent_index == 1);
  REQUIRE(cooked.static_models.GetSize() == 1);
  REQUIRE(cooked.meshes.GetSize() == 1);
  CHECK(cooked.static_models[0].entity_index == 2);
  CHECK(
      cooked.static_models[0].model_id ==
      GenerateResourceIdFromPath<StaticModelResource>(
          COMET_TCHAR("models/box.obj")));
  CHECK(cooked.meshes[0].entity_index == 1);
  CHECK(cooked.meshes[0].model_id == cooked.static_models[0].model_id);
  CHECK(cooked.meshes[0].mesh_id == 7);

  auto file{PackSceneResource(cooked, &allocator)};
  auto same_file{PackSceneResource(cooked, &allocator)};
  CHECK(file.data.GetSize() == same_file.data.GetSize());
  CHECK(
      memory::CompareMemory(
          file.data.GetData(), same_file.data.GetData(), file.data.GetSize()) ==
      0);
  // The ResourceFile header on disk does not contain the ID.
  file.resource_id = kInvalidRawResourceId;
  SceneResource decoded{};
  REQUIRE(TryUnpackSceneResource(file, &allocator, decoded));
  REQUIRE(decoded.entities.GetSize() == cooked.entities.GetSize());
  CHECK(decoded.GetId() == kSceneId);
  for (usize i{0}; i < decoded.entities.GetSize(); ++i) {
    CHECK(decoded.entities[i].id == cooked.entities[i].id);
    CHECK(decoded.entities[i].parent_index == cooked.entities[i].parent_index);
    CHECK(
        decoded.entities[i].transform.position ==
        cooked.entities[i].transform.position);
    CHECK(
        decoded.entities[i].transform.rotation ==
        cooked.entities[i].transform.rotation);
    CHECK(
        decoded.entities[i].transform.scale ==
        cooked.entities[i].transform.scale);
  }
  REQUIRE(decoded.static_models.GetSize() == 1);
  REQUIRE(decoded.meshes.GetSize() == 1);
  CHECK(decoded.static_models[0].model_id == cooked.static_models[0].model_id);
  CHECK(decoded.meshes[0].model_id == cooked.meshes[0].model_id);
  CHECK(decoded.meshes[0].mesh_id == cooked.meshes[0].mesh_id);
}

TEST_CASE(
    "Scene resource rejects malformed binary data without publishing it",
    "[comet][scene][resource]") {
  memory::SystemAllocator allocator{};
  SceneResource cooked{};
  REQUIRE(CookSceneResource(
      MakeDocument(&allocator), kSceneId, &allocator, cooked));
  const auto original{PackSceneResource(cooked, &allocator)};
  REQUIRE(original.resource_id == GetRaw(kSceneId));
  SceneResource decoded{};
  REQUIRE(TryUnpackSceneResource(original, &allocator, decoded));
  for (usize size{0}; size < original.data_size; ++size) {
    auto file{original};
    file.data.Resize(size);
    file.data_size = file.packed_data_size = size;
    CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));
  }
  CHECK(decoded.GetId() == kSceneId);
  CHECK(decoded.entities.GetSize() == 3);

  auto file{original};
  REQUIRE_FALSE(file.descr.IsEmpty());
  file.descr[0] ^= 1;
  CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));
  file = original;
  file.data[0] ^= 1;
  CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));
  file = original;
  file.resource_id = 456;
  CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));
  file = original;
  file.resource_type_id = StaticModelResource::kResourceTypeId;
  CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));
  file = original;
  file.compression_mode = CompressionMode::Lz4;
  CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));
  file = original;
  file.data.PushLast(u8{0});
  ++file.data_size;
  ++file.packed_data_size;
  CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));

  // The first Prism array starts immediately after the record identity.
  constexpr usize kCountOffset{sizeof(RawResourceId) + sizeof(ResourceTypeId)};
  file = original;
  serialization::BinaryWriter count_writer{
      file.data.GetData() + kCountOffset, sizeof(u64)};
  REQUIRE(serialization::Serialize(count_writer, kU64Max));
  CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));
}

TEST_CASE(
    "Prism scene values are validated before publication",
    "[comet][scene][resource]") {
  memory::SystemAllocator scratch{};
  memory::SystemAllocator payload{};
  SceneResource cooked{};
  REQUIRE(
      CookSceneResource(MakeDocument(&scratch), kSceneId, &scratch, cooked));
  SceneResource decoded{};
  REQUIRE(TryUnpackSceneResource(
      PackSceneResource(cooked, &scratch), &scratch, &payload, decoded));
  const auto* previous{decoded.meshes.GetData()};
  REQUIRE(decoded.meshes.GetSize() == 1);

  SECTION("Self parent") { cooked.entities[0].parent_index = 0; }
  SECTION("Non-finite position") {
    cooked.entities[0].transform.position.x =
        std::numeric_limits<f32>::infinity();
  }
  SECTION("Duplicate entity") { cooked.entities[1].id = cooked.entities[0].id; }
  SECTION("Invalid mesh") { cooked.meshes[0].mesh_id = kInvalidMeshSubassetId; }
  SECTION("Conflicting geometry") { cooked.static_models[0].entity_index = 1; }
  SECTION("Unknown owner") { cooked.meshes[0].entity_index = 3; }
  SECTION("Duplicate component") {
    const auto duplicate{cooked.meshes[0]};
    cooked.meshes.PushLast(duplicate);
  }

  CHECK(
      PackSceneResource(cooked, &scratch).resource_id == kInvalidRawResourceId);
  // Bypass the scene cooker to simulate structurally valid but inconsistent
  // data.
  const auto file{resource::internal::PackValidatedPrismValue(
      cooked, static_cast<const SceneResourceData&>(cooked),
      CompressionMode::None, &scratch)};
  REQUIRE(file.resource_id == GetRaw(kSceneId));
  CHECK_FALSE(TryUnpackSceneResource(file, &scratch, &payload, decoded));
  REQUIRE(decoded.meshes.GetData() == previous);
  CHECK(decoded.meshes[0].mesh_id == 7);
  CHECK(decoded.meshes.GetAllocator() == &payload);
}

TEST_CASE(
    "Scene cooking reuses ancestors across interleaved roots",
    "[comet][scene][resource]") {
  memory::SystemAllocator allocator{};
  auto document{GenerateSceneDocument(&allocator)};
  constexpr SceneEntityId kOtherRoot{1, 4};
  constexpr SceneEntityId kSibling{1, 5};
  document.entities.EmplaceLast().id = kGrandchild;
  document.entities.EmplaceLast().id = kOtherRoot;
  document.entities.EmplaceLast().id = kSibling;
  document.entities.EmplaceLast().id = kChild;
  document.entities.EmplaceLast().id = kRoot;
  document.entities[0].parent_id = kChild;
  document.entities[2].parent_id = kChild;
  document.entities[3].parent_id = kRoot;
  auto& transform{document.transforms.EmplaceLast()};
  transform.entity_id = kSibling;
  transform.data.position.x = 5.0f;

  SceneResource cooked{};
  auto validation{SceneValidationResult::Ok()};
  REQUIRE(
      CookSceneResource(document, kSceneId, &allocator, cooked, &validation));
  REQUIRE(validation.HasValue());
  REQUIRE(cooked.entities.GetSize() == 5);
  CHECK(cooked.entities[0].id == kRoot);
  CHECK(cooked.entities[1].id == kChild);
  CHECK(cooked.entities[1].parent_index == 0);
  CHECK(cooked.entities[2].id == kGrandchild);
  CHECK(cooked.entities[2].parent_index == 1);
  CHECK(cooked.entities[3].id == kOtherRoot);
  CHECK(cooked.entities[3].parent_index == kSceneRootIndex);
  CHECK(cooked.entities[4].id == kSibling);
  CHECK(cooked.entities[4].parent_index == 1);
  CHECK(cooked.entities[4].transform.position.x == 5.0f);

  document.entities[4].parent_id = kGrandchild;
  CHECK_FALSE(
      CookSceneResource(document, kSceneId, &allocator, cooked, &validation));
  REQUIRE(validation.HasError());
  CHECK(validation.GetError().error == SceneValidationError::CyclicHierarchy);
  CHECK(validation.GetError().entity_id == kGrandchild);
  REQUIRE(cooked.entities.GetSize() == 5);
  CHECK(cooked.entities[0].parent_index == kSceneRootIndex);
}

TEST_CASE(
    "Empty scenes and deep unordered hierarchies cook iteratively",
    "[comet][scene][resource]") {
  memory::SystemAllocator allocator{};
  SceneResource cooked{};
  auto document{GenerateSceneDocument(&allocator)};
  REQUIRE(CookSceneResource(document, kSceneId, &allocator, cooked));
  auto file{PackSceneResource(cooked, &allocator)};
  SceneResource decoded{};
  REQUIRE(TryUnpackSceneResource(file, &allocator, decoded));
  CHECK(decoded.entities.IsEmpty());

  constexpr u32 kCount{4096};
  for (u32 i{kCount}; i > 0; --i) {
    auto& entity{document.entities.EmplaceLast()};
    entity.id = {1, i};
    if (i > 1) entity.parent_id = {1, i - 1};
  }
  REQUIRE(CookSceneResource(document, kSceneId, &allocator, cooked));
  REQUIRE(cooked.entities.GetSize() == kCount);
  CHECK(cooked.entities[0].parent_index == kSceneRootIndex);
  for (u32 i{1}; i < kCount; ++i) {
    CHECK(cooked.entities[i].parent_index == i - 1);
  }
  document.entities[0].parent_id = document.entities[0].id;
  CHECK_FALSE(CookSceneResource(document, kSceneId, &allocator, cooked));
  CHECK(cooked.entities.GetSize() == kCount);
}

TEST_CASE(
    "Scene unpack supports empty and partial sparse tables with "
    "separate allocators",
    "[comet][scene][resource]") {
  memory::SystemAllocator scratch{};
  memory::SystemAllocator payload{};
  SceneResource decoded{};
  // Reuse the same destination so an empty decode must remove old entries.
  for (const auto mask : {3u, 1u, 2u, 0u}) {
    auto document{MakeDocument(&scratch)};
    if (mask & 1u) {
      auto& light{document.lights.EmplaceLast()};
      light.entity_id = kRoot;
    }
    if (mask & 2u) {
      auto& camera{document.cameras.EmplaceLast()};
      camera.entity_id = kRoot;
    }
    SceneResource cooked{};
    REQUIRE(CookSceneResource(document, kSceneId, &scratch, cooked));
    REQUIRE(TryUnpackSceneResource(
        PackSceneResource(cooked, &scratch), &scratch, &payload, decoded));
    CHECK(decoded.entities.GetSize() == 3);
    CHECK(decoded.lights.GetSize() == ((mask & 1u) ? 1u : 0u));
    CHECK(decoded.cameras.GetSize() == ((mask & 2u) ? 1u : 0u));
    CHECK(decoded.entities.GetAllocator() == &payload);
    CHECK(decoded.lights.GetAllocator() == &payload);
    CHECK(decoded.cameras.GetAllocator() == &payload);
  }

  auto empty{GenerateSceneDocument(&scratch)};
  SceneResource cooked{};
  REQUIRE(CookSceneResource(empty, kSceneId, &scratch, cooked));
  REQUIRE(TryUnpackSceneResource(
      PackSceneResource(cooked, &scratch), &scratch, &payload, decoded));
  CHECK(decoded.entities.IsEmpty());
  CHECK(decoded.meshes.IsEmpty());
  CHECK(decoded.static_models.IsEmpty());
  CHECK(decoded.meshes.GetAllocator() == &payload);
  CHECK(decoded.lights.IsEmpty());
  CHECK(decoded.cameras.IsEmpty());
}

TEST_CASE(
    "Scene skinning resolves forward references independently of hierarchy",
    "[comet][scene][resource]") {
  memory::SystemAllocator allocator{};
  auto document{GenerateSceneDocument(&allocator)};
  constexpr auto path{COMET_TCHAR("models/rig.gltf")};
  document.entities.EmplaceLast().id = kChild;
  document.entities.EmplaceLast().id = kGrandchild;
  document.entities.EmplaceLast().id = kRoot;
  document.entities[1].parent_id = kChild;
  auto& skeleton{document.skeletons.EmplaceLast()};
  skeleton.entity_id = kRoot;
  skeleton.data.asset_path.path = TString{path};
  for (const auto id : {kChild, kGrandchild}) {
    auto& mesh{document.skinned_meshes.EmplaceLast()};
    mesh.entity_id = id;
    mesh.data.asset_path.path = TString{path};
    mesh.data.mesh_id = 1;
    mesh.data.skeleton_entity_id = kRoot;
  }
  auto& animation{document.animations.EmplaceLast()};
  animation.entity_id = kRoot;
  animation.data.asset_path.path = TString{path};
  animation.data.clip = TString{COMET_TCHAR("Walk")};
  animation.data.speed = 2.0f;

  SceneResource cooked{};
  REQUIRE(CookSceneResource(document, kSceneId, &allocator, cooked));
  REQUIRE(cooked.entities.GetSize() == 3);
  REQUIRE(cooked.skinned_meshes.GetSize() == 2);
  REQUIRE(cooked.skeletons.GetSize() == 1);
  REQUIRE(cooked.animations.GetSize() == 1);
  CHECK(cooked.skeletons[0].entity_index == 2);
  CHECK(cooked.animations[0].entity_index == 2);
  CHECK(cooked.skinned_meshes[0].skeleton_index == 2);
  CHECK(cooked.skinned_meshes[1].skeleton_index == 2);
  CHECK(cooked.entities[1].parent_index == 0);
  CHECK(
      cooked.skeletons[0].skeleton_id ==
      GenerateResourceIdFromPath<SkeletonResource>(path));
  CHECK(
      cooked.animations[0].clip_id ==
      animation::GenerateAnimationClipId(COMET_TCHAR("models/rig.gltf|Walk")));
  SceneResource decoded{};
  REQUIRE(TryUnpackSceneResource(
      PackSceneResource(cooked, &allocator), &allocator, decoded));
  CHECK(decoded.skinned_meshes[0].mesh_id == 1);
  CHECK(decoded.skinned_meshes[1].skeleton_index == 2);
  CHECK(decoded.animations[0].speed == 2.0f);
  cooked.skinned_meshes[1].skeleton_index = 0;
  CHECK(
      PackSceneResource(cooked, &allocator).resource_id ==
      kInvalidRawResourceId);
  document.skinned_meshes[0].data.skeleton_entity_id = kChild;
  CHECK_FALSE(CookSceneResource(document, kSceneId, &allocator, cooked));
  document.skinned_meshes[0].data.skeleton_entity_id = kRoot;
  decoded.animations[0].loop_mode = static_cast<SceneLoopMode>(3);
  CHECK(
      PackSceneResource(decoded, &allocator).resource_id ==
      kInvalidRawResourceId);
  decoded.animations[0].loop_mode = SceneLoopMode::Loop;
  decoded.animations[0].speed = std::numeric_limits<f32>::infinity();
  CHECK(
      PackSceneResource(decoded, &allocator).resource_id ==
      kInvalidRawResourceId);

  cooked.skinned_meshes[1].skeleton_index = 2;
  document.animations[0].data.clip = TString{};
  auto validation{SceneValidationResult::Ok()};
  prism::ValidationDiagnostic diagnostic{};
  CHECK_FALSE(CookSceneResource(
      document, kSceneId, &allocator, cooked, &validation, &diagnostic));
  CHECK(diagnostic.GetPath() == "comet.scene.SceneAnimation.clip");
  REQUIRE(validation.HasError());
  CHECK(validation.GetError().error == SceneValidationError::InvalidAnimation);
  CHECK(validation.GetError().entity_id == kRoot);
  CHECK(AreStringsEqual(
      validation.GetError().GetMessage(), "comet.scene.SceneAnimation.clip"));
  REQUIRE(cooked.animations.GetSize() == 1);
  CHECK(cooked.animations[0].speed == 2.0f);

  CHECK(IsValidScenePlayback(0.0f, SceneLoopMode::Loop));
  CHECK_FALSE(IsValidScenePlayback(1.0f, 3));
  CHECK_FALSE(IsValidScenePlayback(-1.0f, SceneLoopMode::Inherit));
  document.animations[0].data.clip = TString{COMET_TCHAR("Walk")};
  REQUIRE(CookSceneResource(
      document, kSceneId, &allocator, cooked, &validation, &diagnostic));
  CHECK(validation.HasValue());
  CHECK(diagnostic.violation.rule == prism::ValidationRule::None);
  CHECK(diagnostic.GetPath().empty());

  document.animations[0].data.speed = -1.0f;
  CHECK_FALSE(CookSceneResource(document, kSceneId, &allocator, cooked));
}

TEST_CASE(
    "Prism resource constraints guard publication and report the field",
    "[comet][scene][resource]") {
  memory::SystemAllocator allocator{};
  PrismResource<SceneCamera> camera{};
  camera.id = 123;
  camera.value.fov = 180.0f;
  prism::ValidationDiagnostic diagnostic{};
  CHECK(
      PackPrismResource(camera, &allocator, &diagnostic).resource_id ==
      kInvalidRawResourceId);
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Maximum);
  CHECK(PackPrismValue(camera, camera.value, &allocator).data.IsEmpty());

  // Bypass validation to exercise rejection of malformed input on disk.
  const auto invalid{resource::internal::PackValidatedPrismValue(
      camera, camera.value, CompressionMode::None, &allocator)};
  REQUIRE(invalid.resource_id == camera.id);
  camera.value.fov = 60.0f;
  CHECK_FALSE(
      TryUnpackPrismResource(invalid, &allocator, camera, {}, &diagnostic));
  CHECK(camera.value.fov == 60.0f);
  CHECK(diagnostic.GetPath() == "comet.scene.SceneCamera.fov");

  const auto valid{PackPrismResource(camera, &allocator, &diagnostic)};
  CHECK(diagnostic.GetPath().empty());
  CHECK(TryUnpackPrismResource(valid, &allocator, camera, {}, &diagnostic));
}

TEST_CASE(
    "Scene property bounds compose with dependent view checks",
    "[comet][scene][resource]") {
  SceneCamera camera{};
  camera.fov = 179.0f;
  camera.near_plane = .001f;
  CHECK(IsValidSceneCamera(camera));
  camera.fov = 180.0f;
  CHECK_FALSE(IsValidSceneCamera(camera));
  camera.fov = 1.0f;
  camera.far_plane = camera.near_plane;
  CHECK_FALSE(ValidatePrism(camera));
  CHECK_FALSE(IsValidSceneCamera(camera));

  SceneLight light{};
  light.cascade_lambda = 1.0f;
  CHECK(IsValidSceneLight(light));
  light.cascade_count = 5;
  CHECK_FALSE(IsValidSceneLight(light));
  light.cascade_count = 1;
  light.intensity = std::numeric_limits<f32>::infinity();
  CHECK_FALSE(IsValidSceneLight(light));
  light.intensity = 0.0f;
  light.range = 0.0f;
  CHECK_FALSE(IsValidSceneLight(light));
  light.range = 1.0f;
  light.type = light::LightType::Unknown;
  CHECK_FALSE(IsValidSceneLight(light));
  light.type = static_cast<light::LightType>(4);
  CHECK_FALSE(IsValidSceneLight(light));
  light.type = light::LightType::Spot;
  prism::ValidationDiagnostic diagnostic{};
  REQUIRE_FALSE(ValidatePrism(light, diagnostic));
  CHECK(diagnostic.GetProperty() == "outer_angle");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::ExclusiveMinimum);
  light.outer_angle = .5f;
  light.inner_angle = .5f;
  CHECK(IsValidSceneLight(light));
  light.inner_angle = .6f;
  REQUIRE_FALSE(ValidatePrism(light, diagnostic));
  CHECK(diagnostic.GetProperty() == "inner_angle");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::LessEqual);
  light.inner_angle = .0f;
  light.outer_angle = static_cast<f32>(math::kHalfPi);
  CHECK_FALSE(IsValidSceneLight(light));
  light.outer_angle = .5f;
  light.color.x = -1.0f;
  CHECK_FALSE(IsValidSceneLight(light));
}

TEST_CASE(
    "Scene views are sparse, validated and remapped with the hierarchy",
    "[comet][scene][resource]") {
  memory::SystemAllocator allocator{};
  auto document{MakeDocument(&allocator)};
  auto& light{document.lights.EmplaceLast()};
  light.entity_id = kGrandchild;
  light.data.type = light::LightType::Spot;
  light.data.intensity = 6.0f;
  light.data.inner_angle = 0.3f;
  light.data.outer_angle = 0.4f;
  light.data.shadows = true;
  auto& camera{document.cameras.EmplaceLast()};
  camera.entity_id = kChild;
  camera.data.is_main = true;
  camera.data.fov = 70.0f;
  camera.data.near_plane = 0.2f;
  camera.data.far_plane = 200.0f;
  SceneResource cooked{};
  REQUIRE(CookSceneResource(document, kSceneId, &allocator, cooked));
  REQUIRE(cooked.lights.GetSize() == 1);
  REQUIRE(cooked.cameras.GetSize() == 1);
  CHECK(cooked.lights[0].entity_index == 2);
  CHECK(cooked.cameras[0].entity_index == 1);
  auto file{PackSceneResource(cooked, &allocator)};
  REQUIRE(file.resource_id == GetRaw(kSceneId));
  memory::SystemAllocator payload{};
  SceneResource decoded{};
  REQUIRE(TryUnpackSceneResource(file, &allocator, &payload, decoded));
  REQUIRE(decoded.lights.GetSize() == 1);
  REQUIRE(decoded.cameras.GetSize() == 1);
  CHECK(decoded.lights[0].data.intensity == 6.0f);
  CHECK(decoded.lights[0].data.shadows);
  CHECK(decoded.cameras[0].data.fov == 70.0f);
  CHECK(decoded.cameras[0].data.is_main);
  CHECK(decoded.cameras[0].data.far_plane == 200.0f);
  cooked.lights[0].entity_index = 3;
  CHECK(
      PackSceneResource(cooked, &allocator).resource_id ==
      kInvalidRawResourceId);
  cooked.lights[0].entity_index = 2;
  cooked.cameras[0].data.near_plane = 0.0f;
  CHECK(
      PackSceneResource(cooked, &allocator).resource_id ==
      kInvalidRawResourceId);

  const auto check_error{[&](SceneValidationError expected) {
    const auto result{ValidateSceneDocument(document, &allocator)};
    REQUIRE(result.HasError());
    CHECK(result.GetError().error == expected);
  }};

  document.lights[0].data.outer_angle = 0.1f;
  check_error(SceneValidationError::InvalidLight);
  document.lights[0].data.outer_angle = 0.4f;
  const auto duplicate_light{document.lights[0]};
  document.lights.PushLast(duplicate_light);
  check_error(SceneValidationError::DuplicateLight);
  document.lights.PopLast();
  auto& second{document.cameras.EmplaceLast()};
  second.entity_id = kRoot;
  second.data.is_main = true;
  check_error(SceneValidationError::MultipleMainCameras);
  second.data.is_main = false;
  CHECK(ValidateSceneDocument(document, &allocator).HasValue());
  // A camera must not inherit a singular transform.
  document.transforms[0].data.scale.x = 0.0f;
  CHECK_FALSE(CookSceneResource(document, kSceneId, &allocator, cooked));
  document.transforms[0].data.scale.x = 2.0f;
  second.data.far_plane = std::numeric_limits<f32>::infinity();
  check_error(SceneValidationError::InvalidCamera);
}

TEST_CASE(
    "View validation follows shared ancestors across unrelated branches",
    "[comet][scene][resource]") {
  memory::SystemAllocator allocator{};
  auto document{GenerateSceneDocument(&allocator)};
  constexpr SceneEntityId kUnused{1, 4};
  constexpr SceneEntityId kSibling{1, 5};
  document.entities.EmplaceLast().id = kUnused;
  document.entities.EmplaceLast().id = kRoot;
  for (const auto id : {kChild, kSibling}) {
    auto& entity{document.entities.EmplaceLast()};
    entity.id = id;
    entity.parent_id = kRoot;
  }

  auto& singular{document.transforms.EmplaceLast()};
  singular.entity_id = kUnused;
  singular.data.scale.z = .0f;
  document.lights.EmplaceLast().entity_id = kChild;
  auto& camera{document.cameras.EmplaceLast()};
  camera.entity_id = kSibling;
  camera.data.is_main = true;

  SceneResource cooked{};
  REQUIRE(CookSceneResource(document, kSceneId, &allocator, cooked));
  REQUIRE(ValidateSceneResource(cooked, &allocator));
  SECTION("A singular shared ancestor invalidates both views") {
    singular.entity_id = kRoot;
    CHECK_FALSE(CookSceneResource(document, kSceneId, &allocator, cooked));
    CHECK(ValidateSceneResource(cooked, &allocator));
    cooked.entities[1].transform.scale.z = .0f;
  }
  SECTION("A second main camera is invalid even with distinct sorted owners") {
    auto& second{cooked.cameras.EmplaceLast()};
    second.entity_index = 3;
    cooked.cameras[0].entity_index = 2;
    second.data.is_main = true;
  }
  SECTION("All local rotations still require unit length") {
    cooked.entities[0].transform.rotation.w = 2.0f;
  }
  SECTION("Cooked light properties use nested Prism validation") {
    cooked.lights[0].data.color.z = -1.0f;
  }
  SECTION("A malformed owner cannot index the pose cache") {
    cooked.cameras[0].entity_index = kU32Max;
  }
  CHECK_FALSE(ValidateSceneResource(cooked, &allocator));
  CHECK(
      PackSceneResource(cooked, &allocator).resource_id ==
      kInvalidRawResourceId);
}

TEST_CASE(
    "Game component tables retain their payload and reject invalid owners",
    "[comet][scene][resource]") {
  memory::SystemAllocator scratch{};
  memory::SystemAllocator payload{};
  SceneResource cooked{};
  REQUIRE(
      CookSceneResource(MakeDocument(&scratch), kSceneId, &scratch, cooked));
  auto& table{cooked.components.EmplaceLast()};
  constexpr schar kName[]{"game.Stats"};
  table.type_name = Array<u8>::FromData(
      &scratch, reinterpret_cast<const u8*>(kName), sizeof(kName) - 1);
  table.entity_indices = Array<u32>{&scratch};
  table.entity_indices.PushLast(u32{0});
  table.data = Array<u8>{&scratch};
  table.data.PushLast(u8{42});
  table.data.PushLast(u8{0});

  SceneResource decoded{};
  REQUIRE(TryUnpackSceneResource(
      PackSceneResource(cooked, &scratch), &scratch, &payload, decoded));
  REQUIRE(decoded.components.GetSize() == 1);
  const auto& row{decoded.components[0]};
  CHECK(GetComponentName(row) == kName);
  CHECK(row.type_name.GetAllocator() == &payload);
  CHECK(row.entity_indices.GetAllocator() == &payload);
  CHECK(row.data.GetAllocator() == &payload);
  const auto* previous{row.data.GetData()};

  SECTION("Duplicate") { table.entity_indices.PushLast(u32{0}); }
  SECTION("Out of range") { table.entity_indices[0] = 3; }
  SECTION("Missing owner") { table.entity_indices.Clear(); }
  SECTION("Embedded null") { table.type_name[1] = 0; }
  SECTION("Empty name") { table.type_name.Clear(); }
  SECTION("Reserved namespace") {
    constexpr schar kReserved[]{"comet.scene.Player"};
    table.type_name = Array<u8>::FromData(
        &scratch, reinterpret_cast<const u8*>(kReserved),
        sizeof(kReserved) - 1);
  }

  CHECK(
      PackSceneResource(cooked, &scratch).resource_id == kInvalidRawResourceId);
  const auto file{resource::internal::PackValidatedPrismValue(
      cooked, static_cast<const SceneResourceData&>(cooked),
      CompressionMode::None, &scratch)};
  CHECK_FALSE(TryUnpackSceneResource(file, &scratch, &payload, decoded));
  REQUIRE(decoded.components[0].data.GetData() == previous);
  CHECK(decoded.components[0].data[0] == 42);
}

}  // namespace comettests
}  // namespace comet
