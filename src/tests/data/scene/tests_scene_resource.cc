// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include <limits>

#include "catch2/catch_test_macros.hpp"
#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/core/serialization/math_serialization.h"
#include "comet/core/serialization/serialization.h"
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
  model.data.asset_path = TString::WithAllocator(allocator);
  model.data.asset_path = COMET_TCHAR("models/box.obj");
  auto& mesh{document.meshes.EmplaceLast()};
  mesh.entity_id = kChild;
  mesh.data.asset_path = TString::WithAllocator(allocator);
  mesh.data.asset_path = COMET_TCHAR("models/box.obj");
  mesh.data.mesh_id = 7;
  return document;
}
}  // namespace

TEST_CASE("Scene cooking resolves hierarchy and persistent model IDs",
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
  CHECK(cooked.entities[1].transform.position == document.transforms[0].data.position);
  CHECK(cooked.entities[1].transform.rotation == document.transforms[0].data.rotation);
  CHECK(cooked.entities[1].transform.scale == document.transforms[0].data.scale);
  CHECK(cooked.entities[2].id == kGrandchild);
  CHECK(cooked.entities[2].parent_index == 1);
  REQUIRE(cooked.static_models.GetSize() == 1);
  REQUIRE(cooked.meshes.GetSize() == 1);
  CHECK(cooked.static_models[0].entity_index == 2);
  CHECK(cooked.static_models[0].model_id ==
        GenerateResourceIdFromPath<StaticModelResource>(
            COMET_TCHAR("models/box.obj")));
  CHECK(cooked.meshes[0].entity_index == 1);
  CHECK(cooked.meshes[0].model_id == cooked.static_models[0].model_id);
  CHECK(cooked.meshes[0].mesh_id == 7);

  auto file{PackSceneResource(cooked, &allocator)};
  auto same_file{PackSceneResource(cooked, &allocator)};
  CHECK(file.data.GetSize() == same_file.data.GetSize());
  CHECK(memory::CompareMemory(file.data.GetData(), same_file.data.GetData(),
                              file.data.GetSize()) == 0);
  // The ResourceFile header on disk does not contain the ID.
  file.resource_id = kInvalidRawResourceId;
  SceneResource decoded{};
  REQUIRE(TryUnpackSceneResource(file, &allocator, decoded));
  REQUIRE(decoded.entities.GetSize() == cooked.entities.GetSize());
  CHECK(decoded.GetId() == kSceneId);
  for (usize i{0}; i < decoded.entities.GetSize(); ++i) {
    CHECK(decoded.entities[i].id == cooked.entities[i].id);
    CHECK(decoded.entities[i].parent_index == cooked.entities[i].parent_index);
    CHECK(decoded.entities[i].transform.position == cooked.entities[i].transform.position);
    CHECK(decoded.entities[i].transform.rotation == cooked.entities[i].transform.rotation);
    CHECK(decoded.entities[i].transform.scale == cooked.entities[i].transform.scale);
  }
  REQUIRE(decoded.static_models.GetSize() == 1);
  REQUIRE(decoded.meshes.GetSize() == 1);
  CHECK(decoded.static_models[0].model_id == cooked.static_models[0].model_id);
  CHECK(decoded.meshes[0].model_id == cooked.meshes[0].model_id);
  CHECK(decoded.meshes[0].mesh_id == cooked.meshes[0].mesh_id);
}

TEST_CASE("Scene resource rejects malformed binary data without publishing it",
          "[comet][scene][resource]") {
  memory::SystemAllocator allocator{};
  SceneResource cooked{};
  REQUIRE(CookSceneResource(MakeDocument(&allocator), kSceneId, &allocator, cooked));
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
  file.data[0] = static_cast<u8>(kSceneResourceVersion + 1);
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

  // Header: version, ID, count. First entity: persistent ID, parent index.
  constexpr usize kParentOffset{sizeof(u32) + sizeof(RawResourceId) +
                                sizeof(u32) + 2 * sizeof(u64)};
  file = original;
  serialization::BinaryWriter writer{file.data.GetData() + kParentOffset,
                                     sizeof(u32)};
  REQUIRE(serialization::Serialize(writer, u32{0}));
  CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));

  // Oversized counts, non-finite transforms, and duplicate persistent IDs
  // are rejected even if the outer resource header is internally consistent.
  constexpr usize kCountOffset{sizeof(u32) + sizeof(RawResourceId)};
  file = original;
  serialization::BinaryWriter count_writer{file.data.GetData() + kCountOffset,
                                           sizeof(u32)};
  REQUIRE(serialization::Serialize(count_writer, kMaxSceneEntityCount + 1));
  CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));

  file = original;
  serialization::BinaryWriter position_writer{
      file.data.GetData() + kParentOffset + sizeof(u32), sizeof(f32)};
  REQUIRE(serialization::Serialize(position_writer,
                                    std::numeric_limits<f32>::infinity()));
  CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));

  file = original;
  constexpr usize kEntitySize{2 * sizeof(u64) + sizeof(u32) + 10 * sizeof(f32)};
  memory::CopyMemory(file.data.GetData() + kParentOffset - 2 * sizeof(u64) +
                         kEntitySize,
                     file.data.GetData() + kParentOffset - 2 * sizeof(u64),
                     2 * sizeof(u64));
  CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));

  memory::SystemAllocator payload_allocator{};
  SceneResource separate{};
  REQUIRE(TryUnpackSceneResource(original, &allocator, &payload_allocator,
                                 separate));
  CHECK(separate.entities.GetSize() == 3);

  // Invalid mesh references must not be published by Pack or Unpack.
  file = original;
  // The mesh table is last in this fixture. Its final field is the mesh ID.
  const auto kMeshIdOffset{file.data.GetSize() - sizeof(u32)};
  serialization::BinaryWriter mesh_writer{file.data.GetData() + kMeshIdOffset,
                                           sizeof(u32)};
  REQUIRE(serialization::Serialize(mesh_writer, u32{0}));
  CHECK_FALSE(TryUnpackSceneResource(file, &allocator, decoded));
  cooked.meshes[0].mesh_id = 0;
  CHECK(PackSceneResource(cooked, &allocator).resource_id == kInvalidRawResourceId);
  cooked.meshes[0].mesh_id = 7;
  cooked.static_models[0].entity_index = 1;
  CHECK(PackSceneResource(cooked, &allocator).resource_id == kInvalidRawResourceId);
  cooked.static_models[0].entity_index = 2;

  cooked.entities[1].id = cooked.entities[0].id;
  CHECK(PackSceneResource(cooked, &allocator).resource_id == kInvalidRawResourceId);
}

TEST_CASE(
    "Scene tables reject unknown, duplicate and malformed records atomically",
    "[comet][scene][resource]") {
  memory::SystemAllocator scratch{};
  memory::SystemAllocator payload{};
  SceneResource cooked{};
  REQUIRE(
      CookSceneResource(MakeDocument(&scratch), kSceneId, &scratch, cooked));
  const auto original{PackSceneResource(cooked, &scratch)};
  SceneResource decoded{};
  REQUIRE(TryUnpackSceneResource(original, &scratch, &payload, decoded));
  REQUIRE(decoded.meshes.GetSize() == 1);
  const auto* previous{decoded.meshes.GetData()};

  constexpr usize entity_size{2 * sizeof(u64) + sizeof(u32) + 10 * sizeof(f32)};
  constexpr usize first{sizeof(RawResourceId) + 3 * sizeof(u32) +
                        3 * entity_size};
  constexpr usize second{first + 5 * sizeof(u32) + sizeof(RawResourceId)};
  const auto corrupt = [&](usize offset, u32 value) {
    auto file{original};
    REQUIRE(offset + sizeof(u32) <= file.data.GetSize());
    serialization::BinaryWriter writer{file.data.GetData() + offset,
                                       sizeof(u32)};
    REQUIRE(serialization::Serialize(writer, value));
    CHECK_FALSE(TryUnpackSceneResource(file, &scratch, &payload, decoded));
    CHECK(decoded.meshes.GetData() == previous);
    CHECK(decoded.meshes[0].mesh_id == 7);
  };
  corrupt(first - sizeof(u32), kU32Max);  // Table count.
  corrupt(first, kU32Max);                // Unknown type.
  corrupt(first + sizeof(u32), 2);        // Unsupported row version.
  corrupt(first + 2 * sizeof(u32), 0);
  corrupt(first + 2 * sizeof(u32), kU32Max);
  corrupt(first + 3 * sizeof(u32), 1);  // Truncated payload.
  corrupt(first + 3 * sizeof(u32), kU32Max);
  corrupt(second, 1);                    // Repeated static model table.
  corrupt(second + 4 * sizeof(u32), 3);  // Owner outside the hierarchy.

  // The wire order is independent of the order in which handlers attach.
  auto reordered{original};
  const auto tail{original.data.GetSize() - second};
  memory::CopyMemory(reordered.data.GetData() + first,
                     original.data.GetData() + second, tail);
  memory::CopyMemory(reordered.data.GetData() + first + tail,
                     original.data.GetData() + first, second - first);
  REQUIRE(TryUnpackSceneResource(reordered, &scratch, &payload, decoded));
  CHECK(decoded.static_models[0].entity_index == 2);
  CHECK(decoded.meshes[0].entity_index == 1);
  const auto duplicate{cooked.meshes[0]};
  cooked.meshes.PushLast(duplicate);
  CHECK(PackSceneResource(cooked, &scratch).resource_id ==
        kInvalidRawResourceId);
}

TEST_CASE("Legacy version 4 scene rows load as sparse components",
          "[comet][scene][resource]") {
  memory::SystemAllocator scratch{};
  memory::SystemAllocator payload{};
  ResourceFile file{};
  file.resource_type_id = SceneResource::kResourceTypeId;
  file.resource_id = GetRaw(kSceneId);
  file.data = Array<u8>{&scratch};
  file.data.Resize(512);
  serialization::BinaryWriter writer{file.data.GetData(), file.data.GetSize()};
  const auto write = [&](const auto&... values) {
    return (serialization::Serialize(writer, values) && ...);
  };
  const auto none{kInvalidRawResourceId};
  REQUIRE(write(u32{4}, file.resource_id, u32{2}));
  REQUIRE(write(kRoot, kSceneRootIndex, SceneTransform{}, none, none, u32{0},
                RawResourceId{7}, none, u32{0}, kSceneRootIndex,
                RawResourceId{8}, 1.5f, u8{2}));
  REQUIRE(write(kChild, u32{0}, SceneTransform{}, none, none, u32{0}, none,
                RawResourceId{9}, u32{1}, u32{0}, none, 1.0f, u8{0}));
  REQUIRE(write(u32{0}, u32{0}));
  file.data.Resize(writer.GetOffset());
  file.data_size = file.packed_data_size = file.data.GetSize();
  SceneResource decoded{};
  REQUIRE(TryUnpackSceneResource(file, &scratch, &payload, decoded));
  REQUIRE(decoded.skeletons.GetSize() == 1);
  REQUIRE(decoded.animations.GetSize() == 1);
  REQUIRE(decoded.skinned_meshes.GetSize() == 1);
  CHECK(decoded.skeletons[0].skeleton_id == SkeletonResourceId{7});
  CHECK(decoded.animations[0].clip_id == animation::AnimationClipId{8});
  CHECK(decoded.animations[0].speed == 1.5f);
  CHECK(decoded.animations[0].loop_mode == 2);
  CHECK(decoded.skinned_meshes[0].entity_index == 1);
  CHECK(decoded.skinned_meshes[0].skeleton_index == 0);
  CHECK(decoded.skinned_meshes.GetAllocator() == &payload);
  const auto repacked{PackSceneResource(decoded, &scratch)};
  REQUIRE_FALSE(repacked.data.IsEmpty());
  CHECK(repacked.data[0] == kSceneResourceVersion);
}

TEST_CASE("Empty scenes and deep unordered hierarchies cook iteratively",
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

TEST_CASE("Scene unpack supports empty and partial sparse tables with "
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
    REQUIRE(TryUnpackSceneResource(PackSceneResource(cooked, &scratch),
                                   &scratch, &payload, decoded));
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
  REQUIRE(TryUnpackSceneResource(PackSceneResource(cooked, &scratch), &scratch,
                                 &payload, decoded));
  CHECK(decoded.entities.IsEmpty());
  CHECK(decoded.meshes.IsEmpty());
  CHECK(decoded.static_models.IsEmpty());
  CHECK(decoded.meshes.GetAllocator() == &payload);
  CHECK(decoded.lights.IsEmpty());
  CHECK(decoded.cameras.IsEmpty());
}

TEST_CASE("Scene skinning resolves forward references independently of hierarchy",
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
  skeleton.data.asset_path = TString{path};
  for (const auto id : {kChild, kGrandchild}) {
    auto& mesh{document.skinned_meshes.EmplaceLast()};
    mesh.entity_id = id;
    mesh.data.asset_path = TString{path};
    mesh.data.mesh_id = 1;
    mesh.data.skeleton_entity_id = kRoot;
  }
  auto& animation{document.animations.EmplaceLast()};
  animation.entity_id = kRoot;
  animation.data.asset_path = TString{path};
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
  CHECK(cooked.skeletons[0].skeleton_id ==
        GenerateResourceIdFromPath<SkeletonResource>(path));
  CHECK(
      cooked.animations[0].clip_id ==
      animation::GenerateAnimationClipId(COMET_TCHAR("models/rig.gltf|Walk")));
  SceneResource decoded{};
  REQUIRE(TryUnpackSceneResource(PackSceneResource(cooked, &allocator),
                                 &allocator, decoded));
  CHECK(decoded.skinned_meshes[0].mesh_id == 1);
  CHECK(decoded.skinned_meshes[1].skeleton_index == 2);
  CHECK(decoded.animations[0].speed == 2.0f);
  cooked.skinned_meshes[1].skeleton_index = 0;
  CHECK(PackSceneResource(cooked, &allocator).resource_id == kInvalidRawResourceId);
  document.skinned_meshes[0].data.skeleton_entity_id = kChild;
  CHECK_FALSE(CookSceneResource(document, kSceneId, &allocator, cooked));
  document.skinned_meshes[0].data.skeleton_entity_id = kRoot;
  document.animations[0].data.speed = -1.0f;
  CHECK_FALSE(CookSceneResource(document, kSceneId, &allocator, cooked));
}

TEST_CASE("Scene views are sparse, validated and remapped with the hierarchy",
          "[comet][scene][resource]") {
  memory::SystemAllocator allocator{};
  auto document{MakeDocument(&allocator)};
  auto& light{document.lights.EmplaceLast()};
  light.entity_id = kGrandchild;
  light.data.type = 2;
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
  CHECK(PackSceneResource(cooked, &allocator).resource_id == kInvalidRawResourceId);
  cooked.lights[0].entity_index = 2;
  cooked.cameras[0].data.near_plane = 0.0f;
  CHECK(PackSceneResource(cooked, &allocator).resource_id == kInvalidRawResourceId);

  document.lights[0].data.outer_angle = 0.1f;
  CHECK(ValidateSceneDocument(document, &allocator).error == SceneValidationError::InvalidLight);
  document.lights[0].data.outer_angle = 0.4f;
  const auto duplicate_light{document.lights[0]};
  document.lights.PushLast(duplicate_light);
  CHECK(ValidateSceneDocument(document, &allocator).error == SceneValidationError::DuplicateLight);
  document.lights.TakeLast();
  auto& second{document.cameras.EmplaceLast()};
  second.entity_id = kRoot;
  second.data.is_main = true;
  CHECK(ValidateSceneDocument(document, &allocator).error == SceneValidationError::MultipleMainCameras);
  second.data.is_main = false;
  CHECK(ValidateSceneDocument(document, &allocator).IsValid());
  // A camera must not inherit a singular transform.
  document.transforms[0].data.scale.x = 0.0f;
  CHECK_FALSE(CookSceneResource(document, kSceneId, &allocator, cooked));
  document.transforms[0].data.scale.x = 2.0f;
  second.data.far_plane = std::numeric_limits<f32>::infinity();
  CHECK(ValidateSceneDocument(document, &allocator).error == SceneValidationError::InvalidCamera);
}

}  // namespace comettests
}  // namespace comet
