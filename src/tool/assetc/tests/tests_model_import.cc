// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <cmath>
#include <string_view>
#include "assimp/Importer.hpp"
#include "assimp/postprocess.h"
#include "assimp/scene.h"
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/file_system/file_system.h"
#include "comet/core/math/geometry.h"
#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/core/memory/memory_utils.h"
#include "comet/data/resource/scene/scene_resource.h"
#include "comet/data/resource/model/model_resource.h"
#include "comet/data/resource/animation/animation_resource.h"

namespace {
using namespace comet;
using namespace resource;

// Match ModelExporter::OnSceneLoading; the actual cooked data below comes
// from assetc, not this independent Assimp inspection.
constexpr auto kImportFlags{
    aiProcess_Triangulate | aiProcess_JoinIdenticalVertices |
    aiProcess_ImproveCacheLocality | aiProcess_LimitBoneWeights |
    aiProcess_FindInvalidData | aiProcess_GenSmoothNormals |
    aiProcess_CalcTangentSpace | aiProcess_FlipUVs};

TString ResourcePath(RawResourceId id) {
  tchar buffer[GetCharCount<RawResourceId>() + 1]{};
  usize length{0};
  ConvertToStr(id, buffer, sizeof(buffer) / sizeof(tchar), &length);
  return TString{COMET_TCHAR("resources")} / buffer;
}

StaticModelResource ReadStatic(CTStringView asset, memory::Allocator* allocator) {
  const auto id{GenerateResourceIdFromPath<StaticModelResource>(asset)};
  ResourceFile file{};
  file.data = Array<u8>{allocator};
  file.descr = Array<u8>{allocator};
  REQUIRE(ReadResourceFile(ResourcePath(GetRaw(id)), file));
  REQUIRE(file.resource_type_id == StaticModelResource::kResourceTypeId);
  StaticModelResource model{};
  REQUIRE(TryUnpackStaticModelResource(file, allocator, allocator, &model));
  REQUIRE(model.GetId() == id);
  return model;
}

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

math::Mat4 NestedWorld() {
  // T(2,0,0) * T(0,3,0) * Rz(90) * S(2,3,1) * T(1,0,0).
  return math::Mat4{0.0f, 2.0f, 0.0f, 0.0f,
                   -3.0f, 0.0f, 0.0f, 0.0f,
                   0.0f, 0.0f, 1.0f, 0.0f,
                   2.0f, 5.0f, 0.0f, 1.0f};
}
}  // namespace

TEST_CASE("Model import preserves nested nodes and shared source geometry",
          "[comet][model][import]") {
  Assimp::Importer importer{};
  const auto* scene{importer.ReadFile("assets/hierarchy.gltf", kImportFlags)};
  INFO(importer.GetErrorString());
  REQUIRE(scene != nullptr);
  REQUIRE(scene->mRootNode != nullptr);
  const auto* parent{scene->mRootNode->FindNode(aiString{"Parent"})};
  const auto* pivot{scene->mRootNode->FindNode(aiString{"Pivot"})};
  const auto* nested{scene->mRootNode->FindNode(aiString{"Nested"})};
  const auto* multi{scene->mRootNode->FindNode(aiString{"Multi"})};
  const auto* after_multi{scene->mRootNode->FindNode(aiString{"AfterMulti"})};
  const auto* shared{scene->mRootNode->FindNode(aiString{"Shared"})};
  REQUIRE((parent && pivot && nested && multi && after_multi && shared));
  REQUIRE(parent->mNumMeshes == 1);
  REQUIRE(pivot->mNumMeshes == 0);
  REQUIRE(nested->mNumMeshes == 1);
  REQUIRE(multi->mNumMeshes == 2);
  REQUIRE(after_multi->mNumMeshes == 1);
  REQUIRE(shared->mNumMeshes == 1);
  CHECK(pivot->mParent == parent);
  CHECK(nested->mParent == pivot);
  CHECK(after_multi->mParent == multi);
  CHECK(parent->mMeshes[0] == nested->mMeshes[0]);
  CHECK(parent->mMeshes[0] == shared->mMeshes[0]);

  memory::SystemAllocator allocator{};
  const auto model{ReadStatic(COMET_CTSTRING_VIEW("hierarchy.gltf"), &allocator)};
  REQUIRE(model.meshes.GetSize() == 3);
  REQUIRE(model.nodes.GetSize() == 7);
  REQUIRE(model.mesh_references.GetSize() == 6);
  for (usize i{0}; i < model.meshes.GetSize(); ++i) {
    const auto& mesh{model.meshes[i]};
    CHECK(mesh.internal_id == i + 1);
    CHECK(mesh.resource_id == model.id);
    CHECK(mesh.type == geometry::MeshType::Static);
    CHECK(mesh.indices.GetSize() == 3);
    CHECK(mesh.vertices.GetSize() == 3);
  }

  const std::string_view names[]{"Parent", "Pivot", "Nested", "Multi",
                                 "AfterMulti", "Shared"};
  for (usize i{0}; i < 6; ++i) {
    const auto& name{model.nodes[i + 1].name};
    CHECK(std::string_view(name.GetData(), name.GetSize()) == names[i]);
  }
  CHECK(model.nodes[0].parent_index == kInvalidModelNodeIndex);
  CHECK(model.nodes[1].parent_index == 0);
  CHECK(model.nodes[2].parent_index == 1);
  CHECK(model.nodes[3].parent_index == 2);
  CHECK(model.nodes[4].parent_index == 0);
  CHECK(model.nodes[5].parent_index == 4);
  CHECK(model.nodes[6].parent_index == 0);

  CHECK(Near(model.nodes[1].local,
             math::ToTranslateMatrix(math::Vec3{2.0f, 0.0f, 0.0f})));
  CHECK(Near(model.nodes[2].local,
             math::Mat4{0.0f, 2.0f, 0.0f, 0.0f,
                        -3.0f, 0.0f, 0.0f, 0.0f,
                        0.0f, 0.0f, 1.0f, 0.0f,
                        0.0f, 3.0f, 0.0f, 1.0f}));
  CHECK(Near(model.nodes[3].local,
             math::ToTranslateMatrix(math::Vec3{1.0f, 0.0f, 0.0f})));
  CHECK(Near(model.nodes[0].local * model.nodes[1].local *
             model.nodes[2].local * model.nodes[3].local, NestedWorld()));
  CHECK(Near(model.nodes[4].local,
             math::ToTranslateMatrix(math::Vec3{0.0f, 0.0f, 4.0f})));
  CHECK(Near(model.nodes[5].local,
             math::ToTranslateMatrix(math::Vec3{0.0f, 0.0f, 2.0f})));
  CHECK(Near(model.nodes[6].local,
             math::ToTranslateMatrix(math::Vec3{-4.0f, 0.0f, 0.0f})));

  const u32 node_indices[]{1, 3, 4, 4, 5, 6};
  const u32 mesh_indices[]{0, 0, 1, 2, 0, 0};
  for (usize i{0}; i < 6; ++i) {
    CHECK(model.mesh_references[i].node_index == node_indices[i]);
    CHECK(model.mesh_references[i].mesh_index == mesh_indices[i]);
    MaterialResourceId material{};
    const auto* resolved{TryResolveStaticMesh(model, mesh_indices[i] + 1, material)};
    CHECK(resolved == &model.meshes[mesh_indices[i]]);
    CHECK(material == model.mesh_references[i].material_resource_id);
  }
  MaterialResourceId unused{};
  CHECK(TryResolveStaticMesh(model, 0, unused) == nullptr);
  CHECK(TryResolveStaticMesh(model, 4, unused) == nullptr);
  CHECK(model.mesh_references[2].material_resource_id !=
        model.mesh_references[3].material_resource_id);
  CHECK(model.mesh_references[0].material_resource_id ==
        model.mesh_references[5].material_resource_id);

}

TEST_CASE("Static mesh subasset IDs are independent of node traversal",
          "[comet][model][import]") {
  memory::SystemAllocator allocator{};
  const auto original{ReadStatic(COMET_CTSTRING_VIEW("hierarchy.gltf"), &allocator)};
  const auto reordered{ReadStatic(COMET_CTSTRING_VIEW("hierarchy_reordered.gltf"),
                                  &allocator)};
  REQUIRE(original.meshes.GetSize() == reordered.meshes.GetSize());
  REQUIRE(reordered.mesh_references.GetSize() == 6);
  CHECK(reordered.mesh_references[0].mesh_index == 1);
  for (usize i{0}; i < original.meshes.GetSize(); ++i) {
    CHECK(original.meshes[i].internal_id == reordered.meshes[i].internal_id);
    CHECK(original.meshes[i].vertices.GetSize() == reordered.meshes[i].vertices.GetSize());
    CHECK(original.meshes[i].indices == reordered.meshes[i].indices);
    for (usize j{0}; j < original.meshes[i].vertices.GetSize(); ++j) {
      CHECK(original.meshes[i].vertices[j].position ==
            reordered.meshes[i].vertices[j].position);
    }
  }
}

TEST_CASE("Rig without animation clips is exported as skeletal",
          "[comet][model][import]") {
  Assimp::Importer importer{};
  const auto* scene{
      importer.ReadFile("assets/rig_without_clips.gltf", kImportFlags)};
  INFO(importer.GetErrorString());
  REQUIRE(scene != nullptr);
  REQUIRE(scene->mNumMeshes == 1);
  REQUIRE(scene->mMeshes[0]->HasBones());
  REQUIRE(scene->mMeshes[0]->mNumBones == 1);
  CHECK(scene->mMeshes[0]->mBones[0]->mNumWeights == 3);
  CHECK_FALSE(scene->HasAnimations());

  memory::SystemAllocator allocator{};
  constexpr auto path{COMET_CTSTRING_VIEW("rig_without_clips.gltf")};
  const auto model_id{GenerateResourceIdFromPath<SkeletalModelResource>(path)};
  const auto skeleton_id{GenerateResourceIdFromPath<SkeletonResource>(path)};
  ResourceFile file{};
  file.data = Array<u8>{&allocator};
  file.descr = Array<u8>{&allocator};
  REQUIRE(ReadResourceFile(ResourcePath(GetRaw(model_id)), file));
  SkeletalModelResource model{};
  REQUIRE(TryUnpackSkeletalModelResource(file, &allocator, &allocator, &model));
  CHECK(model.skeleton_id == GetRaw(skeleton_id));
  REQUIRE(model.meshes.GetSize() == 1);
  CHECK(model.meshes[0].type == geometry::MeshType::Skinned);
  REQUIRE(model.meshes[0].vertices.GetSize() == 3);
  for (const auto& vertex : model.meshes[0].vertices) {
    CHECK(vertex.joint_indices[0] == 1);
    CHECK(vertex.joint_weights[0] == 1.0f);
  }

  REQUIRE(ReadResourceFile(ResourcePath(GetRaw(skeleton_id)), file));
  SkeletonResource skeleton{};
  REQUIRE(TryUnpackSkeletonResource(file, &allocator, &allocator, &skeleton));
  CHECK(skeleton.skeleton.id == GetRaw(skeleton_id));
  REQUIRE(skeleton.skeleton.joints.GetSize() == 3);
  CHECK(skeleton.skeleton.joints[0].parent_index ==
        geometry::kInvalidSkeletonJointIndex);
  CHECK(skeleton.skeleton.joints[1].parent_index == 0);
  auto expected_inverse_bind{math::Mat4{1.0f}};
  expected_inverse_bind[3][1] = -3.0f;
  CHECK(Near(skeleton.skeleton.joints[1].bind_pose_inv, expected_inverse_bind));
  CHECK_FALSE(Exists(ResourcePath(GetRaw(
      GenerateResourceIdFromPath<StaticModelResource>(path)))));
  CHECK_FALSE(Exists(ResourcePath(GetRaw(
      animation::GenerateQualifiedAnimationClipId(path, "MoveJoint")))));
}

TEST_CASE("Animated rigs preserve skinning, hierarchy and skeleton identity",
          "[comet][model][import]") {
  Assimp::Importer importer{};
  const auto* scene{importer.ReadFile("assets/animated_rig.gltf", kImportFlags)};
  INFO(importer.GetErrorString());
  REQUIRE(scene != nullptr);
  REQUIRE(scene->HasAnimations());
  REQUIRE(scene->mMeshes[0]->HasBones());

  memory::SystemAllocator allocator{};
  constexpr auto path{COMET_CTSTRING_VIEW("animated_rig.gltf")};
  const auto model_id{GenerateResourceIdFromPath<SkeletalModelResource>(path)};
  const auto skeleton_id{GenerateResourceIdFromPath<SkeletonResource>(path)};
  ResourceFile file{};
  file.data = Array<u8>{&allocator};
  file.descr = Array<u8>{&allocator};
  REQUIRE(ReadResourceFile(ResourcePath(GetRaw(model_id)), file));
  SkeletalModelResource model{};
  REQUIRE(TryUnpackSkeletalModelResource(file, &allocator, &allocator, &model));
  CHECK(model.skeleton_id == GetRaw(skeleton_id));
  REQUIRE(model.nodes.GetSize() == 3);
  REQUIRE(model.meshes.GetSize() == 1);
  REQUIRE(model.mesh_references.GetSize() == 1);
  CHECK(model.mesh_references[0].node_index == 2);
  CHECK(model.mesh_references[0].mesh_index == 0);
  CHECK(model.meshes[0].type == geometry::MeshType::Skinned);
  REQUIRE(model.meshes[0].vertices.GetSize() == 3);
  for (const auto& vertex : model.meshes[0].vertices) {
    CHECK(vertex.joint_indices[0] == 1);
    CHECK(vertex.joint_weights[0] == 1.0f);
  }
  CHECK(Exists(ResourcePath(GetRaw(skeleton_id))));
  const auto clip_id{animation::GenerateQualifiedAnimationClipId(path, "MoveJoint")};
  ResourceFile clip_file{};
  clip_file.data = Array<u8>{&allocator};
  clip_file.descr = Array<u8>{&allocator};
  REQUIRE(ReadResourceFile(ResourcePath(GetRaw(clip_id)), clip_file));
  CHECK(clip_file.resource_type_id == AnimationClipResource::kResourceTypeId);
  AnimationClipResource clip{};
  REQUIRE(
      TryUnpackAnimationClipResource(clip_file, &allocator, &allocator, &clip));
  CHECK(clip.clip.id == clip_id);
  CHECK(clip.clip.frame_count > 0);
}

TEST_CASE("Skeletal resources preserve rigid geometry and shared references",
          "[comet][model][import]") {
  memory::SystemAllocator allocator{};
  constexpr auto path{COMET_CTSTRING_VIEW("mixed_rig.gltf")};
  const auto id{GenerateResourceIdFromPath<SkeletalModelResource>(path)};
  ResourceFile file{};
  file.data = Array<u8>{&allocator};
  file.descr = Array<u8>{&allocator};
  REQUIRE(ReadResourceFile(ResourcePath(GetRaw(id)), file));
  SkeletalModelResource model{};
  REQUIRE(TryUnpackSkeletalModelResource(file, &allocator, &allocator, &model));
  REQUIRE(model.meshes.GetSize() == 2);
  REQUIRE(model.mesh_references.GetSize() == 3);
  REQUIRE(model.nodes.GetSize() == 5);
  CHECK(model.meshes[0].type == geometry::MeshType::Skinned);
  CHECK(model.meshes[1].type == geometry::MeshType::Static);
  CHECK(model.mesh_references[0].mesh_index == 0);
  CHECK(model.mesh_references[1].mesh_index == 1);
  CHECK(model.mesh_references[2].mesh_index == 1);
  CHECK(model.nodes[3].local[3][0] == 3.0f);
  CHECK(model.nodes[4].local[3][1] == 4.0f);
  for (const auto& vertex : model.meshes[1].vertices) {
    for (usize i{0}; i < geometry::kMaxSkeletonJointCount; ++i) {
      CHECK(vertex.joint_weights[i] == 0.0f);
      CHECK(vertex.joint_indices[i] == geometry::kInvalidSkeletonJointIndex);
    }
  }
  auto packed{PackSkeletalModelResource(model, CompressionMode::Lz4, &allocator)};
  SkeletalModelResource decoded{};
  REQUIRE(
      TryUnpackSkeletalModelResource(packed, &allocator, &allocator, &decoded));
  CHECK(decoded.meshes[1].type == geometry::MeshType::Static);
  MaterialResourceId material{};
  CHECK(TryResolveStaticMesh(decoded, 2, material) == &decoded.meshes[1]);
  CHECK_FALSE(TryResolveStaticMesh(decoded, 1, material));
  CHECK_FALSE(TryResolveSkinnedMesh(decoded, 2, material));

  const auto scene_id{GenerateResourceIdFromPath<SceneResource>(
      COMET_CTSTRING_VIEW("rigid_part.cscene"))};
  ResourceFile rigid{};
  rigid.data = Array<u8>{&allocator};
  rigid.descr = Array<u8>{&allocator};
  REQUIRE(ReadResourceFile(ResourcePath(GetRaw(scene_id)), rigid));
  SceneResource scene{};
  REQUIRE(TryUnpackSceneResource(rigid, &allocator, scene));
  REQUIRE(scene.meshes.GetSize() == 1);
  CHECK_FALSE(scene.meshes[0].model_id);
  CHECK(scene.meshes[0].skeletal_model_id == id);
  CHECK(scene.skeletons.IsEmpty());
  model.meshes[1].type = geometry::MeshType::Unknown;
  CHECK(PackSkeletalModelResource(model, CompressionMode::None, &allocator)
            .resource_id == kInvalidRawResourceId);
}

TEST_CASE("Sparse mesh IDs resolve only unambiguous material bindings",
          "[comet][model][import]") {
  memory::SystemAllocator allocator{};
  auto model{ReadStatic(COMET_CTSTRING_VIEW("hierarchy.gltf"), &allocator)};
  constexpr u32 kSparseId{4097};
  model.meshes[0].internal_id = kSparseId;
  auto file{PackStaticModelResource(model, CompressionMode::None, &allocator)};
  StaticModelResource decoded{};
  REQUIRE(TryUnpackStaticModelResource(file, &allocator, &allocator, &decoded));
  MaterialResourceId material{};
  CHECK(TryResolveStaticMesh(decoded, 1, material) == nullptr);
  CHECK(TryResolveStaticMesh(decoded, kSparseId, material) ==
        &decoded.meshes[0]);
  CHECK(material == model.mesh_references[0].material_resource_id);

  model.mesh_references[0].material_resource_id = {};
  file = PackStaticModelResource(model, CompressionMode::None, &allocator);
  REQUIRE(TryUnpackStaticModelResource(file, &allocator, &allocator, &decoded));
  CHECK(TryResolveStaticMesh(decoded, kSparseId, material) == nullptr);
  model.meshes[1].internal_id = kSparseId;
  CHECK(PackStaticModelResource(model, CompressionMode::None, &allocator)
            .resource_id == kInvalidRawResourceId);
}

TEST_CASE(
    "Prism models restore mesh ownership and reject malformed records",
    "[comet][model][import]") {
  memory::SystemAllocator allocator{};
  auto model{ReadStatic(COMET_CTSTRING_VIEW("hierarchy.gltf"), &allocator)};
  auto file{PackStaticModelResource(model, CompressionMode::None, &allocator)};
  REQUIRE(file.resource_type_id == StaticModelResource::kResourceTypeId);
  CHECK(file.data_size == GetModelSize(model));
  StaticModelResource decoded{};
  REQUIRE(TryUnpackStaticModelResource(file, &allocator, &allocator, &decoded));
  CHECK(decoded.nodes.GetSize() == model.nodes.GetSize());
  CHECK(decoded.mesh_references.GetSize() == model.mesh_references.GetSize());

  REQUIRE_FALSE(decoded.meshes.IsEmpty());
  for (usize i{0}; i < decoded.meshes.GetSize(); ++i) {
    const auto& mesh{decoded.meshes[i]};
    CHECK(mesh.resource_id == model.id);
    CHECK(mesh.internal_id == model.meshes[i].internal_id);
    REQUIRE(mesh.vertices.GetSize() == model.meshes[i].vertices.GetSize());
    CHECK(
        memory::CompareMemory(
            mesh.vertices.GetData(), model.meshes[i].vertices.GetData(),
            mesh.vertices.GetSize() * sizeof(geometry::SkinnedVertex)) == 0);
  }
  const auto* previous{decoded.meshes.GetData()};
  REQUIRE_FALSE(file.descr.IsEmpty());
  file.descr[0] ^= 1;
  CHECK_FALSE(
      TryUnpackStaticModelResource(file, &allocator, &allocator, &decoded));
  file.descr[0] ^= 1;
  CHECK(decoded.meshes.GetData() == previous);

  auto oversized{file};
  constexpr usize kCountOffset{sizeof(RawResourceId) + sizeof(ResourceTypeId)};
  serialization::BinaryWriter count{
      oversized.data.GetData() + kCountOffset, sizeof(u64)};
  REQUIRE(serialization::Serialize(count, kU64Max));
  CHECK_FALSE(TryUnpackStaticModelResource(
      oversized, &allocator, &allocator, &decoded));
  CHECK(decoded.meshes.GetData() == previous);

  // The final reference encodes node index, mesh index, and material ID.
  const auto offset{file.data.GetSize() - 3 * sizeof(u32)};
  file.data[offset] = 0xff;
  CHECK_FALSE(
      TryUnpackStaticModelResource(file, &allocator, &allocator, &decoded));
  CHECK(decoded.GetId() == model.GetId());

  auto compressed{
      PackStaticModelResource(model, CompressionMode::Lz4, &allocator)};
  REQUIRE(TryUnpackStaticModelResource(
      compressed, &allocator, &allocator, &decoded));
  compressed.data.Resize(1);
  compressed.packed_data_size = 1;
  CHECK_FALSE(TryUnpackStaticModelResource(
      compressed, &allocator, &allocator, &decoded));

  auto& mesh{model.meshes[0]};
  mesh.type = geometry::MeshType::Unknown;
  CHECK(PackStaticModelResource(model, CompressionMode::None, &allocator)
            .data.IsEmpty());
  mesh.type = geometry::MeshType::Static;
  const auto extents{mesh.local_max_extents};
  mesh.local_max_extents.y = -1.0f;
  CHECK(PackStaticModelResource(model, CompressionMode::None, &allocator)
            .data.IsEmpty());
  mesh.local_max_extents = extents;

  model.nodes[1].parent_index = 1;
  CHECK(
      PackStaticModelResource(model, CompressionMode::None, &allocator)
          .resource_id == kInvalidRawResourceId);
  model.nodes[1].parent_index = 0;
  model.mesh_references[0].mesh_index = kU32Max;
  CHECK(
      PackStaticModelResource(model, CompressionMode::None, &allocator)
          .resource_id == kInvalidRawResourceId);
}

TEST_CASE(
    "Scene cooker preserves camera and all light types",
    "[comet][scene][import]") {
  memory::SystemAllocator allocator{};
  const auto id{GenerateResourceIdFromPath<SceneResource>(
      COMET_CTSTRING_VIEW("scene_views.cscene"))};
  ResourceFile file{};
  file.data = Array<u8>{&allocator};
  file.descr = Array<u8>{&allocator};
  REQUIRE(ReadResourceFile(ResourcePath(GetRaw(id)), file));
  SceneResource scene{};
  REQUIRE(TryUnpackSceneResource(file, &allocator, scene));
  REQUIRE(scene.entities.GetSize() == 4);
  REQUIRE(scene.cameras.GetSize() == 1);
  REQUIRE(scene.lights.GetSize() == 3);
  CHECK(scene.cameras[0].entity_index == 0);
  CHECK(scene.cameras[0].data.is_main);
  CHECK(scene.cameras[0].data.fov == 65.0f);
  CHECK(scene.lights[0].entity_index == 1);
  CHECK(scene.entities[1].parent_index == 0);
  CHECK(scene.lights[0].data.type == light::LightType::Spot);
  CHECK(scene.lights[0].data.shadows);
  CHECK(scene.lights[0].data.intensity == 6.0f);
  CHECK(scene.lights[1].data.type == light::LightType::Point);
  CHECK(scene.lights[2].data.type == light::LightType::Directional);
  CHECK(scene.lights[2].data.cascade_count == 2);
}

TEST_CASE("Nested prefab instances flatten into stable independent rigs",
          "[comet][scene][prefab]") {
  memory::SystemAllocator allocator{};
  const auto id{GenerateResourceIdFromPath<SceneResource>(
      COMET_CTSTRING_VIEW("prefab_scene.cscene"))};
  ResourceFile file{};
  file.data = Array<u8>{&allocator};
  file.descr = Array<u8>{&allocator};
  REQUIRE(ReadResourceFile(ResourcePath(GetRaw(id)), file));
  SceneResource scene{};
  REQUIRE(TryUnpackSceneResource(file, &allocator, scene));
  REQUIRE(scene.entities.GetSize() == 9);
  REQUIRE(scene.lights.GetSize() == 2);
  const auto& a{scene.entities[1]};
  const auto& rig_a{scene.entities[2]};
  const auto& mesh_a{scene.entities[3]};
  const auto& b{scene.entities[5]};
  const auto& rig_b{scene.entities[6]};
  const auto& mesh_b{scene.entities[7]};
  CHECK(a.id == comet::scene::SceneEntityId{0, 0x101});
  CHECK(a.parent_index == 0);
  CHECK(a.transform.position == math::Vec3{3.0f, 0.0f, 0.0f});
  CHECK(b.id == comet::scene::SceneEntityId{0, 0x102});
  CHECK(b.parent_index == kSceneRootIndex);
  CHECK(rig_a.id == comet::scene::SceneEntityId{0x8383f0d516784617ULL,
                                                0x5aa230789854ef81ULL});
  CHECK(mesh_a.id == comet::scene::SceneEntityId{0xea58f537d034e92bULL,
                                                 0x4b8eb5f01a27e3a0ULL});
  CHECK(rig_b.id == comet::scene::SceneEntityId{0x71573993c0caac85ULL,
                                                0x22000c0c1697779cULL});
  CHECK(mesh_b.id == comet::scene::SceneEntityId{0, 0x103});
  CHECK(rig_a.parent_index == 1);
  CHECK(rig_b.parent_index == 5);
  CHECK(mesh_a.parent_index == 2);
  CHECK(mesh_b.parent_index == 6);
  REQUIRE(scene.skinned_meshes.GetSize() == 2);
  REQUIRE(scene.skeletons.GetSize() == 2);
  REQUIRE(scene.animations.GetSize() == 2);
  CHECK(scene.skinned_meshes[0].entity_index == 3);
  CHECK(scene.skinned_meshes[1].entity_index == 7);
  CHECK(scene.skinned_meshes[0].skeleton_index == 2);
  CHECK(scene.skinned_meshes[1].skeleton_index == 6);
  CHECK(scene.skinned_meshes[0].model_id == scene.skinned_meshes[1].model_id);
  CHECK(scene.skinned_meshes[0].mesh_id == scene.skinned_meshes[1].mesh_id);
  CHECK(scene.skeletons[0].entity_index == 2);
  CHECK(scene.skeletons[1].entity_index == 6);
  CHECK(scene.skeletons[0].skeleton_id == scene.skeletons[1].skeleton_id);
  CHECK(scene.animations[0].entity_index == 2);
  CHECK(scene.animations[1].entity_index == 6);
  CHECK(scene.animations[0].clip_id == scene.animations[1].clip_id);
  CHECK(scene.animations[0].speed == 3.0f);
  CHECK(scene.animations[1].speed == 2.0f);
  CHECK(scene.animations[0].loop_mode == comet::scene::SceneLoopMode::Loop);
  CHECK(scene.animations[1].loop_mode == comet::scene::SceneLoopMode::Loop);
  CHECK(scene.lights[0].entity_index == 4);
  CHECK(scene.lights[0].data.intensity == 6.0f);
  CHECK(scene.lights[1].entity_index == 8);
  CHECK(scene.lights[1].data.intensity == 2.0f);
}
