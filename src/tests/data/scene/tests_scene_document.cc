// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/data/scene/scene_document.h"
#include "comet/data/scene/scene_entity_id.h"
#include "comet/data/scene/scene_validation.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <limits>
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/core/reflection/reflection.h"
#include "comet/core/serialization/array_serialization.h"
#include "comet/core/serialization/math_serialization.h"
#include "comet/core/serialization/string_serialization.h"
#include "comet/core/string/c_string.h"
#include "comet/core/type_trait.h"
#include "comet/data/asset/asset_ref.h"

namespace comet {
namespace comettests {
namespace {
using namespace scene;

constexpr SceneEntityId kRootId{1, 23};
constexpr SceneEntityId kChildId{2, 23};
constexpr SceneEntityId kMissingId{3, 23};

SceneValidationFailure RequireValidationFailure(
    const SceneDocument& document, memory::Allocator* allocator,
    prism::ValidationDiagnostic* diagnostic = nullptr) {
  const auto result{ValidateSceneDocument(document, allocator, diagnostic)};
  REQUIRE(result.HasError());
  return result.GetError();
}

TEST_CASE("Scene IDs keep their own validity rules and Prism wire layout",
          "[comet][scene][id128]") {
  static_assert(!is_convertible_v<SceneEntityId, Id128>);
  static_assert(!is_convertible_v<Id128, SceneEntityId>);
  static_assert(GenerateHash(kRootId) == GenerateHash(ToId128(kRootId)));

  SceneEntityId parsed{kRootId};
  constexpr schar kZero[]{"00000000-0000-0000-0000-000000000000"};
  CHECK_FALSE(TryParseSceneEntityId(kZero, sizeof(kZero) - 1, parsed));
  CHECK(parsed == kRootId);

  constexpr schar kText[]{"08070605-0403-0201-100F-0E0D0C0B0A09"};
  REQUIRE(TryParseSceneEntityId(kText, sizeof(kText) - 1, parsed));
  u8 bytes[16]{};
  serialization::BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(serialization::Serialize(writer, parsed));
  REQUIRE(writer.GetOffset() == sizeof(bytes));
  for (usize i{0}; i < sizeof(bytes); ++i) CHECK(bytes[i] == i + 1);
}

TEST_CASE("Scene diagnostics identify the authored entity and failing rule",
          "[comet][scene]") {
  using Formatter = BufferFormatter<SceneEntityId>;
  constexpr SceneEntityId kOwner{0x0123456789abcdefull, 0x0011223344556677ull};
  schar id[37]{};
  REQUIRE(Formatter::Format(kOwner, id, sizeof(id)) == 36);
  CHECK(AreStringsEqual(id, "01234567-89ab-cdef-0011-223344556677"));
  CHECK(Formatter::Format(kOwner, id, 10) == 9);
  CHECK(AreStringsEqual(id, "01234567-"));
  CHECK(Formatter::Format(kOwner, nullptr, 0) == 0);

  memory::SystemAllocator allocator{};
  auto document{GenerateSceneDocument(&allocator)};
  document.entities.EmplaceLast().id = kOwner;
  auto& camera{document.cameras.EmplaceLast()};
  camera.entity_id = kOwner;
  camera.data.fov = 180.0f;
  prism::ValidationDiagnostic diagnostic{};
  auto result{RequireValidationFailure(document, &allocator, &diagnostic)};
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Maximum);
  CHECK(diagnostic.GetPath() == "comet.scene.SceneCamera.fov");
  REQUIRE(result.error == SceneValidationError::InvalidCamera);
  CHECK(result.entity_id == kOwner);
  CHECK(AreStringsEqual(result.GetMessage(), "comet.scene.SceneCamera.fov"));
  camera.data.fov = 90.0f;
  camera.data.far_plane = camera.data.near_plane;
  result = RequireValidationFailure(document, &allocator, &diagnostic);
  CHECK(diagnostic.GetPath() == "comet.scene.SceneCamera.far_plane");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::GreaterThan);
  CHECK(AreStringsEqual(diagnostic.violation.related_property, "near_plane"));
  CHECK(std::get<f32>(diagnostic.violation.bound) == camera.data.near_plane);
  CHECK(AreStringsEqual(
      result.GetMessage(), "comet.scene.SceneCamera.far_plane"));
  document.entities.EmplaceLast().id = kOwner;
  result = RequireValidationFailure(document, &allocator);
  CHECK(AreStringsEqual(result.GetMessage(), "duplicate entity ID"));
}

TEST_CASE(
    "Scene vector constraints identify native components",
    "[scene][validation]") {
  prism::ValidationDiagnostic diagnostic{};
  SceneLight light{};
  light.color.y = -1.0f;
  REQUIRE_FALSE(ValidatePrism(light, diagnostic));
  CHECK(diagnostic.GetPath() == "comet.scene.SceneLight.color.y");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Minimum);

  SceneTransform transform{};
  transform.position.z = std::numeric_limits<f32>::infinity();
  CHECK_FALSE(ValidatePrism(transform, diagnostic));
  CHECK(diagnostic.GetPath() == "comet.scene.SceneTransform.position.z");
  transform.position.z = .0f;
  transform.scale.x = std::numeric_limits<f32>::quiet_NaN();
  CHECK_FALSE(ValidatePrism(transform, diagnostic));
  CHECK(diagnostic.GetPath() == "comet.scene.SceneTransform.scale.x");
  transform.scale.x = -1.0f;
  transform.rotation.w = std::numeric_limits<f32>::quiet_NaN();
  CHECK_FALSE(ValidatePrism(transform, diagnostic));
  CHECK(diagnostic.GetPath() == "comet.scene.SceneTransform.rotation.w");
  transform.rotation.w = 2.0f;
  CHECK(ValidatePrism(transform));
  CHECK_FALSE(IsValidSceneTransform(transform));
}

SceneDocument GenerateTestDocument(memory::Allocator* allocator) {
  auto document{GenerateSceneDocument(allocator)};
  document.name = COMET_TCHAR("Sandbox");

  // Insert the child first to ensure validation is independent of order.
  auto& child{document.entities.EmplaceLast()};
  child.id = kChildId;
  child.parent_id = kRootId;
  child.name = TString::WithAllocator(allocator);
  child.name = COMET_TCHAR("Child");

  auto& root{document.entities.EmplaceLast()};
  root.id = kRootId;
  root.name = TString::WithAllocator(allocator);
  root.name = COMET_TCHAR("Root");

  auto& transform{document.transforms.EmplaceLast()};
  transform.entity_id = kChildId;
  transform.data.position = {1.0f, 2.0f, -3.0f};
  transform.data.rotation = math::Quat{0.0f, 0.0f, 1.0f, 0.0f};
  transform.data.scale = {2.0f, 3.0f, 4.0f};

  auto& model{document.static_models.EmplaceLast()};
  model.entity_id = kChildId;
  model.data.asset_path.path = TString::WithAllocator(allocator);
  model.data.asset_path.path = COMET_TCHAR("models/sponza/Sponza.gltf");

  auto& mesh{document.meshes.EmplaceLast()};
  mesh.entity_id = kRootId;
  mesh.data.asset_path.path = TString::WithAllocator(allocator);
  mesh.data.asset_path.path = COMET_TCHAR("models/triangle.obj");
  mesh.data.mesh_id = 1;

  return document;
}
}  // namespace

TEST_CASE(
    "Scene authoring distinguishes required keys from root defaults",
    "[comet][scene]") {
  using namespace scene;

  constexpr auto document{
      reflection::ReflectionTraits<SceneDocument>::GetProperties()};
  static_assert(document.Get<0>().member == &SceneDocument::version);
  static_assert(document.Get<0>().authoring.is_required);
  static_assert(document.Get<2>().member == &SceneDocument::entities);
  static_assert(document.Get<2>().authoring.is_required);

  constexpr auto entity{
      reflection::ReflectionTraits<SceneEntity>::GetProperties()};
  static_assert(entity.Get<0>().member == &SceneEntity::id);
  static_assert(entity.Get<0>().authoring.is_required);
  static_assert(entity.Get<1>().member == &SceneEntity::parent_id);
  static_assert(!entity.Get<1>().authoring.is_required);
  CHECK(AreStringsEqual(entity.Get<1>().GetAuthoredName(), "parent"));

  const SceneEntity root{};
  CHECK(root.id == kInvalidSceneEntityId);
  CHECK(root.parent_id == kInvalidSceneEntityId);
  static_assert(IsValid(SceneEntityId{0, 1}));
  static_assert(IsValid(SceneEntityId{1, 0}));
}

TEST_CASE("Scene authoring declarations are reflected independently of ECS",
          "[comet][scene]") {
  using namespace scene;

  static_assert(sizeof(SceneEntityId) == 16);
  static_assert(reflection::Reflected<SceneEntityId>);
  static_assert(reflection::Reflected<SceneEntity>);
  static_assert(reflection::Reflected<SceneTransform>);
  static_assert(reflection::Reflected<SceneStaticModel>);
  static_assert(reflection::Reflected<SceneTransformEntry>);
  static_assert(reflection::Reflected<SceneStaticModelEntry>);
  static_assert(reflection::Reflected<SceneMesh>);
  static_assert(reflection::Reflected<SceneMeshEntry>);
  static_assert(reflection::Reflected<SceneSkeleton>);
  static_assert(reflection::Reflected<SceneSkinnedMesh>);
  static_assert(reflection::Reflected<SceneAnimation>);
  static_assert(reflection::Reflected<SceneLight>);
  static_assert(reflection::Reflected<SceneCamera>);
  static_assert(reflection::Reflected<SceneDocument>);
  static_assert(!IsValid(kInvalidSceneEntityId));
  static_assert(IsValid(kRootId));
  static_assert(kRootId != kChildId);

  using ModelRef = AssetRef<asset::Model>;
  static_assert(is_same_v<decltype(SceneStaticModel::asset_path), ModelRef>);
  static_assert(is_same_v<decltype(SceneMesh::asset_path), ModelRef>);
  static_assert(is_same_v<decltype(SceneSkeleton::asset_path), ModelRef>);
  static_assert(is_same_v<decltype(SceneSkinnedMesh::asset_path), ModelRef>);
  static_assert(is_same_v<decltype(SceneAnimation::asset_path), ModelRef>);

  const SceneTransform transform{};
  CHECK(transform.position == math::Vec3{0.0f});
  CHECK((transform.rotation == math::Quat{1.0f, 0.0f, 0.0f, 0.0f}));
  CHECK(transform.scale == math::Vec3{1.0f});

  const SceneDocument document{};
  CHECK(document.version == kSceneDocumentVersion);
  CHECK(document.entities.IsEmpty());
  CHECK(document.transforms.IsEmpty());
  CHECK(document.static_models.IsEmpty());
  CHECK(document.meshes.IsEmpty());
  CHECK(document.skeletons.IsEmpty());
  CHECK(document.skinned_meshes.IsEmpty());
  CHECK(document.animations.IsEmpty());
  CHECK(document.lights.IsEmpty());
  CHECK(document.cameras.IsEmpty());
}

TEST_CASE("Scene validation accepts unordered entities and implicit transforms",
          "[comet][scene]") {
  memory::SystemAllocator allocator{};
  auto document{GenerateTestDocument(&allocator)};

  CHECK(ValidateSceneDocument(document, &allocator).HasValue());
  CHECK(ValidateSceneDocument(SceneDocument{}, &allocator).HasValue());

  // A static model without an explicit transform uses the identity transform.
  document.transforms.Clear();
  CHECK(ValidateSceneDocument(document, &allocator).HasValue());
}

TEST_CASE("Scene validation rejects invalid entity graphs", "[comet][scene]") {
  memory::SystemAllocator allocator{};
  auto document{GenerateTestDocument(&allocator)};

  document.version = kSceneDocumentVersion + 1;
  const auto unsupported{RequireValidationFailure(document, &allocator)};
  CHECK(unsupported.error == SceneValidationError::UnsupportedVersion);
  CHECK(unsupported.entity_id == kInvalidSceneEntityId);
  document.version = kSceneDocumentVersion;

  document.entities[0].id = kInvalidSceneEntityId;
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::InvalidEntityId);

  document.entities[0].id = kRootId;
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::DuplicateEntityId);
  document.entities[0].id = kChildId;

  document.entities[0].parent_id = kMissingId;
  const auto missing{RequireValidationFailure(document, &allocator)};
  CHECK(missing.error == SceneValidationError::MissingParent);
  CHECK(missing.entity_id == kChildId);

  document.entities[0].parent_id = kChildId;
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::CyclicHierarchy);

  document.entities[0].parent_id = kRootId;
  document.entities[1].parent_id = kChildId;
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::CyclicHierarchy);
}

TEST_CASE("Scene validation handles deep hierarchies iteratively",
          "[comet][scene]") {
  memory::SystemAllocator allocator{};
  auto document{GenerateSceneDocument(&allocator)};
  constexpr usize kCount{10000};

  for (usize i{0}; i < kCount; ++i) {
    auto& entity{document.entities.EmplaceLast()};
    entity.id = {1, i + 1};
    entity.parent_id = i == kCount - 1 ? kInvalidSceneEntityId
                                       : SceneEntityId{1, i + 2};
  }

  CHECK(ValidateSceneDocument(document, &allocator).HasValue());
  document.entities.GetLast().parent_id = {1, 1};
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::CyclicHierarchy);
}

TEST_CASE("Scene validation rejects invalid component records",
          "[comet][scene]") {
  memory::SystemAllocator allocator{};
  auto document{GenerateTestDocument(&allocator)};

  document.transforms[0].entity_id = kMissingId;
  const auto missing_owner{RequireValidationFailure(document, &allocator)};
  CHECK(missing_owner.error == SceneValidationError::MissingComponentEntity);
  CHECK(missing_owner.entity_id == kMissingId);
  document.transforms[0].entity_id = kChildId;

  document.transforms.EmplaceLast().entity_id = kChildId;
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::DuplicateTransform);
  document.transforms.Resize(1);

  auto& transform{document.transforms[0].data};
  transform.position.x = std::numeric_limits<f32>::infinity();
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::InvalidTransform);
  transform.position.x = 0.0f;

  transform.rotation = math::Quat{0.0f, 0.0f, 0.0f, 0.0f};
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::InvalidTransform);
  transform.rotation = math::Quat{1.0f, 0.0f, 0.0f, 0.0f};

  transform.scale.y = std::numeric_limits<f32>::quiet_NaN();
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::InvalidTransform);
  transform.scale.y = 1.0f;

  document.static_models[0].entity_id = kMissingId;
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::MissingComponentEntity);
  document.static_models[0].entity_id = kChildId;

  document.static_models.EmplaceLast().entity_id = kChildId;
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::DuplicateStaticModel);
  document.static_models.Resize(1);

  CHECK(ValidateSceneDocument(document, &allocator).HasValue());
}

TEST_CASE("Scene validation rejects malformed or conflicting mesh records",
          "[comet][scene]") {
  memory::SystemAllocator allocator{};
  auto document{GenerateTestDocument(&allocator)};
  auto& mesh{document.meshes[0]};
  mesh.entity_id = kMissingId;
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::MissingComponentEntity);
  mesh.entity_id = kChildId;
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::ConflictingGeometryComponents);
  mesh.entity_id = kRootId;
  mesh.data.mesh_id = 0;
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::InvalidMeshId);
  mesh.data.mesh_id = kU32Max;
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::InvalidMeshId);
  mesh.data.mesh_id = 1;
  mesh.data.asset_path.path = COMET_TCHAR("../model.obj");
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::InvalidAssetPath);
  mesh.data.asset_path.path = COMET_TCHAR("models/triangle.obj");
  const auto duplicate{mesh};
  document.meshes.PushLast(duplicate);
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::DuplicateMesh);
  document.meshes.Resize(1);
  CHECK(ValidateSceneDocument(document, &allocator).HasValue());
}

TEST_CASE(
    "Scene rig errors identify the component owner",
    "[comet][scene][validation]") {
  memory::SystemAllocator allocator{};
  auto document{GenerateSceneDocument(&allocator)};
  document.entities.EmplaceLast().id = kChildId;
  document.entities.EmplaceLast().id = kRootId;
  auto& mesh{document.skinned_meshes.EmplaceLast()};
  mesh.entity_id = kChildId;
  mesh.data.asset_path.path = TString{COMET_TCHAR("models/rig.gltf")};
  mesh.data.mesh_id = 1;
  mesh.data.skeleton_entity_id = kMissingId;

  const auto check_error{[&](SceneValidationError error, const schar* message) {
    const auto result{RequireValidationFailure(document, &allocator)};
    CHECK(result.error == error);
    CHECK(result.entity_id == kChildId);
    CHECK(AreStringsEqual(result.GetMessage(), message));
  }};

  check_error(
      SceneValidationError::InvalidSkeletonReference,
      "skeleton entity does not exist");

  mesh.data.skeleton_entity_id = kRootId;
  check_error(
      SceneValidationError::InvalidSkeletonReference,
      "referenced entity has no skeleton");

  auto& skeleton{document.skeletons.EmplaceLast()};
  skeleton.entity_id = kRootId;
  skeleton.data.asset_path.path = TString{COMET_TCHAR("models/other.gltf")};
  check_error(
      SceneValidationError::InvalidSkeletonReference,
      "skinned mesh and skeleton use different assets");

  skeleton.data.asset_path = mesh.data.asset_path;
  REQUIRE(ValidateSceneDocument(document, &allocator).HasValue());
  const auto duplicate{mesh};
  document.skinned_meshes.PushLast(duplicate);
  check_error(
      SceneValidationError::DuplicateSkinnedMesh, "duplicate skinned mesh");
}

TEST_CASE(
    "Scene animation distinguishes a missing skeleton from a mismatched asset",
    "[comet][scene][validation]") {
  memory::SystemAllocator allocator{};
  auto document{GenerateSceneDocument(&allocator)};
  document.entities.EmplaceLast().id = kRootId;
  auto& animation{document.animations.EmplaceLast()};
  animation.entity_id = kRootId;
  animation.data.asset_path.path = TString{COMET_TCHAR("models/rig.gltf")};
  animation.data.clip = TString{COMET_TCHAR("idle")};

  const auto missing{RequireValidationFailure(document, &allocator)};
  CHECK(missing.error == SceneValidationError::InvalidAnimation);
  CHECK(missing.entity_id == kRootId);
  CHECK(
      AreStringsEqual(missing.GetMessage(), "animation owner has no skeleton"));

  auto& skeleton{document.skeletons.EmplaceLast()};
  skeleton.entity_id = kRootId;
  skeleton.data.asset_path.path = TString{COMET_TCHAR("models/other.gltf")};
  const auto mismatch{RequireValidationFailure(document, &allocator)};
  CHECK(mismatch.error == SceneValidationError::InvalidAnimation);
  CHECK(mismatch.entity_id == kRootId);
  CHECK(AreStringsEqual(mismatch.GetMessage(),
                        "animation and skeleton use different assets"));
}

TEST_CASE("Scene model references use canonical asset-relative paths",
          "[comet][scene]") {
  memory::SystemAllocator allocator{};
  auto document{GenerateTestDocument(&allocator)};
  auto& path{document.static_models[0].data.asset_path.path};

  constexpr const tchar* kInvalidPaths[]{
      COMET_TCHAR(""),
      COMET_TCHAR("/models/model.gltf"),
      COMET_TCHAR("C:/models/model.gltf"),
      COMET_TCHAR("../model.gltf"),
      COMET_TCHAR("models/../model.gltf"),
      COMET_TCHAR("./model.gltf"),
      COMET_TCHAR("models//model.gltf"),
      COMET_TCHAR("models/"),
      COMET_TCHAR("models\\model.gltf")};

  for (const auto* invalid : kInvalidPaths) {
    path = invalid;
    CHECK(
        RequireValidationFailure(document, &allocator).error ==
        SceneValidationError::InvalidAssetPath);
  }

  const tchar embedded_null[]{COMET_TCHAR('a'), COMET_TCHAR('\0'),
                              COMET_TCHAR('b')};
  path = TString{embedded_null, 3};
  CHECK(
      RequireValidationFailure(document, &allocator).error ==
      SceneValidationError::InvalidAssetPath);

  path = COMET_TCHAR("models/model.gltf");
  CHECK(ValidateSceneDocument(document, &allocator).HasValue());
}

TEST_CASE("Scene authoring types work with existing binary reflection",
          "[comet][scene][serialization]") {
  using namespace serialization;

  memory::SystemAllocator allocator{};
  const auto input{GenerateTestDocument(&allocator)};
  usize size{0};
  REQUIRE(GetSerializedSize(input, size));

  auto bytes{Array<u8>::WithCapacity(&allocator, size)};
  bytes.Resize(size);
  BinaryWriter writer{bytes.GetData(), size};
  REQUIRE(Serialize(writer, input));
  CHECK(writer.GetOffset() == size);

  SceneDocument output{};
  BinaryReader reader{bytes.GetData(), size, &allocator, 4096, 128};
  REQUIRE(Deserialize(reader, output));
  REQUIRE(reader.GetRemainingSize() == 0);
  REQUIRE(ValidateSceneDocument(output, &allocator).HasValue());

  CHECK(output.version == input.version);
  CHECK(output.name == input.name);
  REQUIRE(output.entities.GetSize() == 2);
  CHECK(output.entities[0].id == kChildId);
  CHECK(output.entities[0].parent_id == kRootId);
  CHECK(output.entities[0].name == input.entities[0].name);
  CHECK(output.entities[1].id == kRootId);
  CHECK(output.entities[1].parent_id == kInvalidSceneEntityId);

  REQUIRE(output.transforms.GetSize() == 1);
  CHECK(output.transforms[0].entity_id == kChildId);
  CHECK(output.transforms[0].data.position ==
        input.transforms[0].data.position);
  CHECK(output.transforms[0].data.rotation ==
        input.transforms[0].data.rotation);
  CHECK(output.transforms[0].data.scale == input.transforms[0].data.scale);

  REQUIRE(output.static_models.GetSize() == 1);
  CHECK(output.static_models[0].entity_id == kChildId);
  CHECK(output.static_models[0].data.asset_path ==
        input.static_models[0].data.asset_path);

  REQUIRE(output.meshes.GetSize() == 1);
  CHECK(output.meshes[0].entity_id == kRootId);
  CHECK(output.meshes[0].data.asset_path == input.meshes[0].data.asset_path);
  CHECK(output.meshes[0].data.mesh_id == 1);

  SceneDocument limited_output{};
  BinaryReader limited{bytes.GetData(), size, &allocator, 4096, 32};
  CHECK_FALSE(Deserialize(limited, limited_output));
  CHECK(limited.GetError() == ArchiveError::LimitExceeded);

  SceneDocument truncated_output{};
  BinaryReader truncated{bytes.GetData(), size - 1, &allocator, 4096, 128};
  CHECK_FALSE(Deserialize(truncated, truncated_output));
}
}  // namespace comettests
}  // namespace comet
