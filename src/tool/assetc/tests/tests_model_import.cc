// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include <cmath>

#include "assimp/Importer.hpp"
#include "assimp/postprocess.h"
#include "assimp/scene.h"
#include "catch2/catch_test_macros.hpp"

#include "comet/core/file_system/file_system.h"
#include "comet/core/math/geometry.h"
#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/data/resource/model/model_resource.h"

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
  usize length{};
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
  UnpackStaticModelResource(file, allocator, allocator, &model);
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

TEST_CASE("Model import characterizes nested nodes and shared source geometry",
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
  REQUIRE(model.meshes.GetSize() == 6);
  for (usize i{0}; i < model.meshes.GetSize(); ++i) {
    const auto& mesh{model.meshes[i]};
    CHECK(mesh.internal_id == i + 1);
    CHECK(mesh.resource_id == model.id);
    CHECK(mesh.type == geometry::MeshType::Static);
    CHECK(mesh.indices.GetSize() == 3);
    CHECK(mesh.vertices.GetSize() == 3);
  }

  const auto& cooked_parent{model.meshes[0]};
  const auto& cooked_nested{model.meshes[1]};
  const auto& cooked_multi_a{model.meshes[2]};
  const auto& cooked_multi_b{model.meshes[3]};
  const auto& cooked_after_multi{model.meshes[4]};
  const auto& cooked_shared{model.meshes[5]};

  // Known limitation: transform-only nodes disappear; a single-mesh node
  // becomes the parent, but a multi-mesh node does not.
  CHECK(cooked_parent.parent_id == kInvalidRawResourceId);
  CHECK(cooked_nested.parent_id == cooked_parent.internal_id);
  CHECK(cooked_multi_a.parent_id == kInvalidRawResourceId);
  CHECK(cooked_multi_b.parent_id == kInvalidRawResourceId);
  CHECK(cooked_after_multi.parent_id == kInvalidRawResourceId);
  CHECK(cooked_shared.parent_id == kInvalidRawResourceId);

  CHECK(Near(cooked_parent.transform,
             math::ToTranslateMatrix(math::Vec3{2.0f, 0.0f, 0.0f})));
  CHECK(Near(cooked_multi_a.transform,
             math::ToTranslateMatrix(math::Vec3{0.0f, 0.0f, 4.0f})));
  CHECK(Near(cooked_multi_b.transform, cooked_multi_a.transform));
  CHECK(Near(cooked_after_multi.transform,
             math::ToTranslateMatrix(math::Vec3{0.0f, 0.0f, 6.0f})));
  CHECK(Near(cooked_shared.transform,
             math::ToTranslateMatrix(math::Vec3{-4.0f, 0.0f, 0.0f})));

  // Known discrepancy: the nested mesh stores its accumulated transform,
  // rather than the local transform relative to the retained mesh parent.
  auto expected_local{NestedWorld()};
  expected_local[3][0] = 0.0f;
  CHECK(Near(cooked_nested.transform, NestedWorld()));
  CHECK_FALSE(Near(cooked_nested.transform, expected_local));

  // Known limitation: two references to the same Assimp mesh become separate
  // geometry records, even though their vertex and index data are equal.
  CHECK(cooked_parent.internal_id != cooked_shared.internal_id);
  REQUIRE(cooked_parent.indices.GetSize() == cooked_shared.indices.GetSize());
  REQUIRE(cooked_parent.vertices.GetSize() == cooked_shared.vertices.GetSize());
  REQUIRE(cooked_parent.vertices.GetSize() == cooked_parent.indices.GetSize());
  for (usize i{0}; i < cooked_parent.vertices.GetSize(); ++i) {
    CHECK(cooked_parent.vertices[i].position ==
          cooked_shared.vertices[i].position);
    CHECK(cooked_parent.indices[i] == cooked_shared.indices[i]);
  }
  CHECK(cooked_multi_a.material_resource_id !=
        cooked_multi_b.material_resource_id);
}

TEST_CASE("Rig without animation clips is currently exported as static",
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
  const auto model{ReadStatic(path, &allocator)};
  REQUIRE(model.meshes.GetSize() == 1);
  CHECK(model.meshes[0].type == geometry::MeshType::Static);

  // Known discrepancy: ModelExporter classifies by HasAnimations(), not
  // HasBones(). The intended skeletal model and skeleton files are absent.
  CHECK_FALSE(Exists(ResourcePath(GetRaw(
      GenerateResourceIdFromPath<SkeletalModelResource>(path)))));
  CHECK_FALSE(Exists(ResourcePath(GetRaw(
      GenerateResourceIdFromPath<SkeletonResource>(path)))));
}
