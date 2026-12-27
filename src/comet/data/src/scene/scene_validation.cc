// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/scene/scene_validation.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/array.h"
#include "comet/core/container/map.h"
#include "comet/core/math/numeric_utils.h"
#include "comet/core/math/quaternion.h"
#include "comet/core/reflection/reflection_traits.h"
#include "comet/data/resource/asset_path.h"
#include "comet/data/resource/model/mesh_subasset_id.h"
#include "comet/data/resource/scene/scene_data.h"
#include "comet/data/scene/scene_document.h"
#include "scene_validation_internal.h"

namespace comet {
namespace scene {
namespace {
using Error = SceneValidationError;
using internal::EntityIndices;

enum class VisitState : u8 { Unvisited = 0, Visiting, Visited };

constexpr u32 kNoParent{kU32Max};
enum class Geometry : u8 { None, StaticModel, Mesh, Skeleton, SkinnedMesh };

struct EntityState {
  const TString* skeleton_asset{nullptr};
  u32 parent_index{kNoParent};
  VisitState visit{VisitState::Unvisited};
  Geometry geometry{Geometry::None};
  bool has_transform : 1 {false};
  bool has_animation : 1 {false};
  bool has_light : 1 {false};
  bool has_camera : 1 {false};
};

SceneValidationResult IndexEntities(const SceneDocument& document,
                                    EntityIndices& indices) {
  if (!document.entities.IsEmpty()) indices.Reserve(document.entities.GetSize());
  for (u32 i{0}; i < document.entities.GetSize(); ++i) {
    const auto id{document.entities[i].id};

    if (!IsValid(id)) {
      return {Error::InvalidEntityId, id};
    }

    if (indices.TryGet(id) != nullptr) {
      return {Error::DuplicateEntityId, id};
    }

    indices.Set(id, i);
  }

  return {};
}

SceneValidationResult ValidateHierarchy(const SceneDocument& document,
                                        const EntityIndices& indices,
                                        Array<EntityState>& states,
                                        Array<u32>* parent_first) {
  if (parent_first) parent_first->Resize(states.GetSize());
  for (usize i{0}; i < document.entities.GetSize(); ++i) {
    const auto& entity{document.entities[i]};

    if (!IsValid(entity.parent_id)) continue;

    const auto* parent_index{indices.TryGet(entity.parent_id)};

    if (parent_index == nullptr) {
      return {Error::MissingParent, entity.id};
    }

    states[i].parent_index = *parent_index;
  }

  // Reserve a span for each new ancestor chain. Filling it backwards on
  // the second walk emits parents first without recursion or a second sort.
  usize end{0};
  for (usize i{0}; i < states.GetSize(); ++i) {
    auto index{i};

    while (index != kNoParent &&
           states[index].visit == VisitState::Unvisited) {
      auto& state{states[index]};
      state.visit = VisitState::Visiting;
      ++end;
      index = state.parent_index;
    }

    if (index != kNoParent &&
        states[index].visit == VisitState::Visiting) {
      return {Error::CyclicHierarchy, document.entities[index].id};
    }

    index = i;
    auto position{end};
    while (index != kNoParent &&
           states[index].visit == VisitState::Visiting) {
      auto& state{states[index]};
      if (parent_first) (*parent_first)[--position] = static_cast<u32>(index);
      state.visit = VisitState::Visited;
      index = state.parent_index;
    }
  }

  return {};
}

// The caller clears the diagnostic once per document. A successful property
// check must not clear its fixed-size path and message buffers for every row.
template <typename T>
SceneValidationResult ValidateProperties(
    const T& data, Error invalid, prism::ValidationDiagnostic* diagnostic) {
  const schar* property{nullptr};
  if (ValidatePrism(data, prism::ValidationContext{&property, diagnostic}))
    return {};
  if (diagnostic)
    diagnostic->Prepend(reflection::ReflectionTraits<T>::kPrismName);
  return {invalid, kInvalidSceneEntityId, property};
}

struct ComponentValidator {
  const EntityIndices& indices;
  Array<EntityState>& states;
  prism::ValidationDiagnostic* diagnostic;
  bool has_main{false};

  template <typename Table, typename... Rest>
  SceneValidationResult ValidateTables(
      const Table& table, const Rest&... rest) {
    const auto result{ValidateTable(table)};
    if constexpr (sizeof...(rest) > 0) {
      if (result.IsValid()) return ValidateTables(rest...);
    }
    return result;
  }

  template <typename Entry>
  SceneValidationResult ValidateTable(const Array<Entry>& entries) {
    for (const auto& entry : entries) {
      const auto* index{indices.TryGet(entry.entity_id)};
      if (!index) return {Error::MissingComponentEntity, entry.entity_id};

      auto result{Check(entry.data, states[*index])};
      if (!result.IsValid()) {
        result.entity_id = entry.entity_id;
        return result;
      }
    }
    return {};
  }

  SceneValidationResult Check(const SceneTransform& data, EntityState& state) {
    if (state.has_transform) return {Error::DuplicateTransform};
    const auto result{
        ValidateProperties(data, Error::InvalidTransform, diagnostic)};
    if (!result.IsValid()) return result;
    if (!internal::HasUnitRotation(data))
      return {
          Error::InvalidTransform, kInvalidSceneEntityId,
          "rotation must be a unit quaternion"};
    state.has_transform = true;
    return {};
  }

  // Model, rigid mesh, skeleton and skinned mesh share one geometry slot.
  template <typename T>
  SceneValidationResult ClaimGeometry(const T& data, EntityState& state,
                                      Geometry kind, Error duplicate) {
    if (state.geometry == kind) return {duplicate};
    if (state.geometry != Geometry::None)
      return {Error::ConflictingGeometryComponents};

    const auto& path{data.asset_path};
    if (!resource::IsCanonicalAssetPath(path.GetCTStr(), path.GetLength()))
      return {Error::InvalidAssetPath};
    if constexpr (requires { data.mesh_id; }) {
      if (!resource::IsValidMeshSubassetId(data.mesh_id))
        return {Error::InvalidMeshId};
    }

    state.geometry = kind;
    return {};
  }

  SceneValidationResult Check(const SceneStaticModel& data, EntityState& state) {
    return ClaimGeometry(data, state, Geometry::StaticModel,
                         Error::DuplicateStaticModel);
  }

  SceneValidationResult Check(const SceneMesh& data, EntityState& state) {
    return ClaimGeometry(data, state, Geometry::Mesh, Error::DuplicateMesh);
  }

  SceneValidationResult Check(const SceneSkeleton& data, EntityState& state) {
    const auto result{ClaimGeometry(data, state, Geometry::Skeleton,
                                    Error::DuplicateSkeleton)};
    if (result.IsValid()) state.skeleton_asset = &data.asset_path;
    return result;
  }

  SceneValidationResult Check(const SceneSkinnedMesh& data, EntityState& state) {
    const auto result{ClaimGeometry(data, state, Geometry::SkinnedMesh,
                                    Error::ConflictingGeometryComponents)};
    if (!result.IsValid()) return result;

    const auto* index{indices.TryGet(data.skeleton_entity_id)};
    if (!index) return {Error::InvalidSkeletonReference};
    const auto* asset{states[*index].skeleton_asset};
    if (!asset || *asset != data.asset_path)
      return {Error::InvalidSkeletonReference};
    return {};
  }

  SceneValidationResult Check(const SceneAnimation& data, EntityState& state) {
    if (state.has_animation) return {Error::DuplicateAnimation};
    if (!state.skeleton_asset || *state.skeleton_asset != data.asset_path)
      return {Error::InvalidAnimation, kInvalidSceneEntityId,
              "animation requires a skeleton from the same asset"};

    const auto result{
        ValidateProperties(data, Error::InvalidAnimation, diagnostic)};
    if (!result.IsValid()) return result;
    state.has_animation = true;
    return {};
  }

  SceneValidationResult Check(const SceneLight& data, EntityState& state) {
    if (state.has_light) return {Error::DuplicateLight};
    const auto result{
        ValidateProperties(data, Error::InvalidLight, diagnostic)};
    if (!result.IsValid()) return result;
    state.has_light = true;
    return {};
  }

  SceneValidationResult Check(const SceneCamera& data, EntityState& state) {
    if (state.has_camera) return {Error::DuplicateCamera};
    const auto result{
        ValidateProperties(data, Error::InvalidCamera, diagnostic)};
    if (!result.IsValid()) return result;
    if (!internal::ClaimMainCamera(data, has_main))
      return {Error::MultipleMainCameras};
    state.has_camera = true;
    return {};
  }
};

}  // namespace

bool internal::HasUnitRotation(const SceneTransform& transform) {
  constexpr f32 kSquaredLengthTolerance{0.001f};
  const auto& rotation{transform.rotation};
  return math::AreNearlyEqual(
      math::Dot(rotation, rotation), 1.0f, kSquaredLengthTolerance);
}

bool internal::ClaimMainCamera(const SceneCamera& camera, bool& has_main) {
  if (!camera.is_main) return true;
  if (has_main) return false;
  has_main = true;
  return true;
}

bool IsValidScenePlayback(f32 speed, u8 loop_mode) {
  // Check only playback, independent of the authored path and clip name.
  resource::SceneResourceAnimation playback{};
  playback.speed = speed;
  playback.loop_mode = loop_mode;
  return ValidatePrism(playback);
}

bool IsValidSceneTransform(const SceneTransform& data) {
  return ValidatePrism(data) && internal::HasUnitRotation(data);
}

bool IsValidSceneLight(const SceneLight& data) { return ValidatePrism(data); }

bool IsValidSceneCamera(const SceneCamera& data) { return ValidatePrism(data); }

SceneValidationResult ValidateSceneDocument(
    const SceneDocument& document, memory::Allocator* scratch_allocator,
    prism::ValidationDiagnostic* diagnostic) {
  COMET_ASSERT(scratch_allocator != nullptr, "scene::ValidateSceneDocument",
               "scratch allocator is null");

  EntityIndices indices{scratch_allocator};
  return internal::ValidateAndIndex(document, indices, nullptr, diagnostic);
}

SceneValidationResult internal::ValidateAndIndex(
    const SceneDocument& document, EntityIndices& indices,
    Array<u32>* parent_first, prism::ValidationDiagnostic* diagnostic) {
  if (diagnostic) diagnostic->Clear();
  if (document.version != kSceneDocumentVersion) {
    return {Error::UnsupportedVersion};
  }

  if (document.entities.GetSize() > kMaxSceneEntityCount) {
    return {Error::TooManyEntities};
  }

  auto result{IndexEntities(document, indices)};
  if (!result.IsValid()) return result;

  Array<EntityState> states{indices.GetAllocator()};
  states.Resize(document.entities.GetSize());

  result = ValidateHierarchy(document, indices, states, parent_first);
  if (!result.IsValid()) return result;

  // Establish skeleton ownership before resolving mesh and animation links.
  ComponentValidator validator{indices, states, diagnostic};
  return validator.ValidateTables(
      document.transforms, document.static_models, document.meshes,
      document.skeletons, document.skinned_meshes, document.animations,
      document.lights, document.cameras);
}
}  // namespace scene
}  // namespace comet
