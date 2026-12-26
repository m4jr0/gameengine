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
#include "comet/core/math/geometry.h"
#include "comet/core/math/math_scalar.h"
#include "comet/core/math/numeric_utils.h"
#include "comet/core/math/quaternion.h"
#include "comet/data/resource/model/mesh_subasset_id.h"
#include "comet/data/scene/scene_document.h"

namespace comet {
namespace scene {
namespace {
enum class VisitState : u8 { Unvisited = 0, Visiting, Visited };

struct EntityState {
  usize parent_index{kInvalidIndex};
  VisitState visit{VisitState::Unvisited};
  bool has_transform{false};
  bool has_static_model{false};
  bool has_mesh{false};
  const TString* skeleton_asset{nullptr};
  bool has_animation{false};
  bool has_light{false};
  bool has_camera{false};
};

using EntityIndices = Map<SceneEntityId, usize>;

SceneValidationResult IndexEntities(const SceneDocument& document,
                                    EntityIndices& indices) {
  for (usize i{0}; i < document.entities.GetSize(); ++i) {
    const auto id{document.entities[i].id};

    if (!IsValid(id)) {
      return {SceneValidationError::InvalidEntityId, id};
    }

    if (indices.TryGet(id) != nullptr) {
      return {SceneValidationError::DuplicateEntityId, id};
    }

    indices.Set(id, i);
  }

  return {};
}

SceneValidationResult ValidateHierarchy(const SceneDocument& document,
                                        const EntityIndices& indices,
                                        Array<EntityState>& states) {
  for (usize i{0}; i < document.entities.GetSize(); ++i) {
    const auto& entity{document.entities[i]};

    if (!IsValid(entity.parent_id)) continue;

    const auto* parent_index{indices.TryGet(entity.parent_id)};

    if (parent_index == nullptr) {
      return {SceneValidationError::MissingParent, entity.id};
    }

    states[i].parent_index = *parent_index;
  }

  // Walk parent links iteratively to detect cycles without recursion.
  for (usize i{0}; i < states.GetSize(); ++i) {
    auto index{i};

    while (index != kInvalidIndex &&
           states[index].visit == VisitState::Unvisited) {
      auto& state{states[index]};
      state.visit = VisitState::Visiting;
      index = state.parent_index;
    }

    if (index != kInvalidIndex &&
        states[index].visit == VisitState::Visiting) {
      return {SceneValidationError::CyclicHierarchy,
              document.entities[index].id};
    }

    index = i;

    while (index != kInvalidIndex &&
           states[index].visit == VisitState::Visiting) {
      auto& state{states[index]};
      state.visit = VisitState::Visited;
      index = state.parent_index;
    }
  }

  return {};
}

bool IsFinite(const math::Vec3& vector) {
  return math::IsFinite(vector.x) &&
         math::IsFinite(vector.y) &&
         math::IsFinite(vector.z);
}

}  // namespace

bool IsValidScenePlayback(f32 speed, u8 loop_mode) {
  SceneAnimation playback{};
  playback.speed = speed;
  playback.loop_mode = loop_mode;
  return ValidatePrism(playback);
}

bool IsValidSceneTransform(const SceneTransform& data) {
  if (!IsFinite(data.position) || !IsFinite(data.scale)) return false;

  const auto& q{data.rotation};

  if (!math::IsFinite(q.x) ||
      !math::IsFinite(q.y) ||
      !math::IsFinite(q.z) ||
      !math::IsFinite(q.w)) {
    return false;
  }

  constexpr f32 kRotationTolerance{0.001f};
  const auto length_squared{math::Dot(q, q)};
  return math::AreNearlyEqual(length_squared, 1.0f, kRotationTolerance);
}

namespace {
bool IsValidAssetPath(const TString& path) {
  // Allow canonical, project-relative paths only.
  if (path.IsEmpty()) return false;

  constexpr auto kSeparator{COMET_TCHAR('/')};
  constexpr auto kDot{COMET_TCHAR('.')};
  usize start{0};

  for (usize i{0}; i <= path.GetLength(); ++i) {
    if (i < path.GetLength() && path[i] != kSeparator) {
      if (path[i] == COMET_TCHAR('\\') || path[i] == COMET_TCHAR(':') ||
          path[i] == COMET_TCHAR('\0')) {
        return false;
      }
      continue;
    }

    const auto length{i - start};

    if (length == 0 ||
        (length == 1 && path[start] == kDot) ||
        (length == 2 && path[start] == kDot && path[start + 1] == kDot)) {
      return false;
    }

    start = i + 1;
  }

  return true;
}

SceneValidationResult ValidateTransforms(const SceneDocument& document,
                                         const EntityIndices& indices,
                                         Array<EntityState>& states) {
  for (const auto& entry : document.transforms) {
    const auto* index{indices.TryGet(entry.entity_id)};

    if (index == nullptr) {
      return {SceneValidationError::MissingComponentEntity, entry.entity_id};
    }

    auto& state{states[*index]};

    if (state.has_transform) {
      return {SceneValidationError::DuplicateTransform, entry.entity_id};
    }

    if (!IsValidSceneTransform(entry.data)) {
      return {SceneValidationError::InvalidTransform, entry.entity_id};
    }

    state.has_transform = true;
  }

  return {};
}

SceneValidationResult ValidateStaticModels(const SceneDocument& document,
                                           const EntityIndices& indices,
                                           Array<EntityState>& states) {
  for (const auto& entry : document.static_models) {
    const auto* index{indices.TryGet(entry.entity_id)};

    if (index == nullptr) {
      return {SceneValidationError::MissingComponentEntity, entry.entity_id};
    }

    auto& state{states[*index]};

    if (state.has_static_model) {
      return {SceneValidationError::DuplicateStaticModel, entry.entity_id};
    }

    if (!IsValidAssetPath(entry.data.asset_path)) {
      return {SceneValidationError::InvalidAssetPath, entry.entity_id};
    }

    state.has_static_model = true;
  }

  return {};
}

SceneValidationResult ValidateMeshes(const SceneDocument& document,
                                     const EntityIndices& indices,
                                     Array<EntityState>& states) {
  for (const auto& entry : document.meshes) {
    const auto* index{indices.TryGet(entry.entity_id)};
    if (index == nullptr) {
      return {SceneValidationError::MissingComponentEntity, entry.entity_id};
    }

    auto& state{states[*index]};
    if (state.has_mesh) {
      return {SceneValidationError::DuplicateMesh, entry.entity_id};
    }
    if (state.has_static_model) {
      return {SceneValidationError::ConflictingGeometryComponents,
              entry.entity_id};
    }
    if (!IsValidAssetPath(entry.data.asset_path)) {
      return {SceneValidationError::InvalidAssetPath, entry.entity_id};
    }
    if (!resource::IsValidMeshSubassetId(entry.data.mesh_id)) {
      return {SceneValidationError::InvalidMeshId, entry.entity_id};
    }

    state.has_mesh = true;
  }
  return {};
}
SceneValidationResult ValidateSkinning(const SceneDocument& document,
                                       const EntityIndices& indices,
                                       Array<EntityState>& states) {
  for (const auto& entry : document.skeletons) {
    const auto* index{indices.TryGet(entry.entity_id)};
    if (!index) return {SceneValidationError::MissingComponentEntity, entry.entity_id};
    auto& state{states[*index]};
    if (state.skeleton_asset)
      return {SceneValidationError::DuplicateSkeleton, entry.entity_id};
    if (state.has_mesh || state.has_static_model)
      return {SceneValidationError::ConflictingGeometryComponents, entry.entity_id};
    if (!IsValidAssetPath(entry.data.asset_path))
      return {SceneValidationError::InvalidAssetPath, entry.entity_id};
    state.skeleton_asset = &entry.data.asset_path;
  }
  for (const auto& entry : document.skinned_meshes) {
    const auto* index{indices.TryGet(entry.entity_id)};
    if (!index) return {SceneValidationError::MissingComponentEntity, entry.entity_id};
    auto& state{states[*index]};
    if (state.has_mesh || state.has_static_model || state.skeleton_asset)
      return {SceneValidationError::ConflictingGeometryComponents, entry.entity_id};
    if (!IsValidAssetPath(entry.data.asset_path))
      return {SceneValidationError::InvalidAssetPath, entry.entity_id};
    if (!resource::IsValidMeshSubassetId(entry.data.mesh_id))
      return {SceneValidationError::InvalidMeshId, entry.entity_id};
    const auto* skeleton{indices.TryGet(entry.data.skeleton_entity_id)};
    if (!skeleton || !states[*skeleton].skeleton_asset ||
        *states[*skeleton].skeleton_asset != entry.data.asset_path)
      return {SceneValidationError::InvalidSkeletonReference, entry.entity_id};
    state.has_mesh = true;
  }
  for (const auto& entry : document.animations) {
    const auto* index{indices.TryGet(entry.entity_id)};
    if (!index) return {SceneValidationError::MissingComponentEntity, entry.entity_id};
    auto& state{states[*index]};
    if (state.has_animation)
      return {SceneValidationError::DuplicateAnimation, entry.entity_id};
    if (!state.skeleton_asset || *state.skeleton_asset != entry.data.asset_path)
      return {SceneValidationError::InvalidAnimation, entry.entity_id,
              "animation requires a skeleton from the same asset"};
    if (entry.data.clip.IsEmpty())
      return {SceneValidationError::InvalidAnimation, entry.entity_id,
              "animation clip name is empty"};
    const schar* property{nullptr};
    if (!ValidatePrism(entry.data, &property))
      return {SceneValidationError::InvalidAnimation, entry.entity_id, property};
    state.has_animation = true;
  }
  return {};
}

const schar* GetLightError(const SceneLight& data) {
  const schar* property{nullptr};
  if (!ValidatePrism(data, &property)) return property;

  const auto& color{data.color};
  if (!IsFinite(color) || color.x < .0f || color.y < .0f || color.z < .0f)
    return "light color must be finite and nonnegative";
  if (data.range <= .0f) return "light range must be positive";
  if (data.shadow_max_distance <= .0f)
    return "light shadow distance must be positive";
  if (data.inner_angle > data.outer_angle)
    return "light inner angle exceeds outer angle";
  if (data.outer_angle >= static_cast<f32>(math::kHalfPi))
    return "light outer angle must be less than 90 degrees";

  constexpr u8 kSpotLight{2};
  if (data.type == kSpotLight && data.outer_angle <= .0f)
    return "spot light outer angle must be positive";
  return nullptr;
}

const schar* GetCameraError(const SceneCamera& data) {
  const schar* property{nullptr};
  if (!ValidatePrism(data, &property)) return property;
  if (data.far_plane <= data.near_plane)
    return "camera far plane must exceed near plane";
  return nullptr;
}

SceneValidationResult ValidateViews(const SceneDocument& document,
                                     const EntityIndices& indices,
                                     Array<EntityState>& states) {
  bool has_main{false};
  for (const auto& entry : document.lights) {
    const auto* index{indices.TryGet(entry.entity_id)};
    if (!index) return {SceneValidationError::MissingComponentEntity, entry.entity_id};
    auto& state{states[*index]};
    if (state.has_light) return {SceneValidationError::DuplicateLight, entry.entity_id};
    if (const auto* error{GetLightError(entry.data)})
      return {SceneValidationError::InvalidLight, entry.entity_id, error};
    state.has_light = true;
  }
  for (const auto& entry : document.cameras) {
    const auto* index{indices.TryGet(entry.entity_id)};
    if (!index) return {SceneValidationError::MissingComponentEntity, entry.entity_id};
    auto& state{states[*index]};
    if (state.has_camera) return {SceneValidationError::DuplicateCamera, entry.entity_id};
    if (const auto* error{GetCameraError(entry.data)})
      return {SceneValidationError::InvalidCamera, entry.entity_id, error};
    if (entry.data.is_main && has_main) return {SceneValidationError::MultipleMainCameras, entry.entity_id};
    has_main |= entry.data.is_main;
    state.has_camera = true;
  }
  return {};
}

}  // namespace

bool IsValidSceneLight(const SceneLight& data) {
  return GetLightError(data) == nullptr;
}

bool IsValidSceneCamera(const SceneCamera& data) {
  return GetCameraError(data) == nullptr;
}

SceneValidationResult ValidateSceneDocument(
    const SceneDocument& document, memory::Allocator* scratch_allocator) {
  COMET_ASSERT(scratch_allocator != nullptr, "scene::ValidateSceneDocument",
               "scratch allocator is null");

  if (document.version != kSceneDocumentVersion) {
    return {SceneValidationError::UnsupportedVersion};
  }

  EntityIndices indices{scratch_allocator};
  auto result{IndexEntities(document, indices)};
  if (!result.IsValid()) return result;

  Array<EntityState> states{scratch_allocator};
  states.Resize(document.entities.GetSize());

  result = ValidateHierarchy(document, indices, states);
  if (!result.IsValid()) return result;

  result = ValidateTransforms(document, indices, states);
  if (!result.IsValid()) return result;

  result = ValidateStaticModels(document, indices, states);
  if (!result.IsValid()) return result;

  result = ValidateMeshes(document, indices, states);
  if (!result.IsValid()) return result;
  result = ValidateSkinning(document, indices, states);
  if (!result.IsValid()) return result;
  return ValidateViews(document, indices, states);
}
}  // namespace scene
}  // namespace comet
