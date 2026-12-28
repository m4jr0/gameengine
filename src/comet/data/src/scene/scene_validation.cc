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
using internal::ModelRole;
using internal::SceneEntityState;
using internal::SceneValidationContext;

SceneValidationResult ValidateDocumentLimits(const SceneDocument& document) {
  if (document.version != kSceneDocumentVersion) {
    return SceneValidationResult::Err({.error = Error::UnsupportedVersion});
  }

  if (document.entities.GetSize() > kMaxSceneEntityCount) {
    return SceneValidationResult::Err({.error = Error::TooManyEntities});
  }

  return SceneValidationResult::Ok();
}

// A component check describes the failure. Only ValidateEntry supplies the
// owner, even when the error concerns a reference to a different entity.
struct ComponentCheckFailure {
  Error error{};
  const schar* detail{nullptr};
};

using ComponentCheckResult = Result<void, ComponentCheckFailure>;

ComponentCheckResult ValidateAssetPath(const TString& path) {
  if (!resource::IsCanonicalAssetPath(path.GetCTStr(), path.GetLength())) {
    return ComponentCheckResult::Err({.error = Error::InvalidAssetPath});
  }
  return ComponentCheckResult::Ok();
}

struct ComponentValidator {
  SceneValidationContext& context;
  prism::ValidationDiagnostic* diagnostic;
  bool has_main{false};

  SceneValidationResult ValidateComponents(const SceneDocument& document) {
    auto result{ValidateTables(
        document.transforms, document.static_models, document.meshes)};
    if (result.HasError()) return result;

    // Register all skeletons before checking either kind of binding. Meshes
    // may reference any skeleton owner, including one later in the document.
    result = ValidateTable(document.skeletons);
    if (result.HasError()) return result;

    return ValidateTables(
        document.skinned_meshes, document.animations, document.lights,
        document.cameras);
  }

 private:
  template <typename T>
  ComponentCheckResult ValidateProperties(const T& data, Error invalid) const {
    const schar* property{nullptr};
    if (ValidatePrism(data, prism::ValidationContext{&property, diagnostic})) {
      return ComponentCheckResult::Ok();
    }

    if (diagnostic != nullptr) {
      diagnostic->Prepend(reflection::ReflectionTraits<T>::kPrismName);
    }

    return ComponentCheckResult::Err({.error = invalid, .detail = property});
  }

  template <typename Table, typename... Rest>
  SceneValidationResult ValidateTables(
      const Table& table, const Rest&... rest) {
    const auto result{ValidateTable(table)};
    if constexpr (sizeof...(rest) > 0) {
      // The first error discards all validation state.
      if (result.HasValue()) return ValidateTables(rest...);
    }

    return result;
  }

  template <typename Entry>
  SceneValidationResult ValidateTable(const Array<Entry>& entries) {
    for (const auto& entry : entries) {
      const auto result{ValidateEntry(entry)};
      if (result.HasError()) return result;
    }

    return SceneValidationResult::Ok();
  }

  template <typename Entry>
  SceneValidationResult ValidateEntry(const Entry& entry) {
    auto* owner{context.FindEntity(entry.entity_id)};
    const auto result{
        owner == nullptr ? ComponentCheckResult::Err(
                               {.error = Error::MissingComponentEntity})
                         : Check(entry.data, *owner)};
    if (result.HasValue()) return SceneValidationResult::Ok();

    const auto& failure{result.GetError()};
    return SceneValidationResult::Err({
        .error = failure.error,
        .entity_id = entry.entity_id,
        .detail = failure.detail,
    });
  }

  ComponentCheckResult Check(
      const SceneTransform& data, SceneEntityState& state) {
    if (state.has_transform) {
      return ComponentCheckResult::Err({.error = Error::DuplicateTransform});
    }

    state.has_transform = true;
    const auto result{ValidateProperties(data, Error::InvalidTransform)};
    if (result.HasError()) return result;

    if (!internal::HasUnitRotation(data)) {
      return ComponentCheckResult::Err({
          .error = Error::InvalidTransform,
          .detail = "rotation must be a unit quaternion",
      });
    }

    return ComponentCheckResult::Ok();
  }

  template <typename T>
  ComponentCheckResult ClaimModelRole(
      const T& data, SceneEntityState& state, ModelRole kind, Error duplicate) {
    if (state.model_role == kind) {
      return ComponentCheckResult::Err({.error = duplicate});
    }

    // Case: a different role already occupies this entity. A mesh and its
    // skeleton, for example, must have separate owners.
    if (state.model_role != ModelRole::None) {
      return ComponentCheckResult::Err(
          {.error = Error::ConflictingGeometryComponents});
    }

    const auto path_result{ValidateAssetPath(data.asset_path)};
    if (path_result.HasError()) return path_result;

    if constexpr (requires { data.mesh_id; }) {
      if (!resource::IsValidMeshSubassetId(data.mesh_id)) {
        return ComponentCheckResult::Err({.error = Error::InvalidMeshId});
      }
    }

    state.model_role = kind;
    return ComponentCheckResult::Ok();
  }

  ComponentCheckResult Check(
      const SceneStaticModel& data, SceneEntityState& state) {
    return ClaimModelRole(
        data, state, ModelRole::StaticModel, Error::DuplicateStaticModel);
  }

  ComponentCheckResult Check(const SceneMesh& data, SceneEntityState& state) {
    return ClaimModelRole(data, state, ModelRole::Mesh, Error::DuplicateMesh);
  }

  ComponentCheckResult Check(
      const SceneSkeleton& data, SceneEntityState& state) {
    const auto result{ClaimModelRole(
        data, state, ModelRole::Skeleton, Error::DuplicateSkeleton)};
    if (result.HasError()) return result;

    state.skeleton_asset = &data.asset_path;
    return ComponentCheckResult::Ok();
  }

  ComponentCheckResult Check(
      const SceneSkinnedMesh& data, SceneEntityState& state) {
    const auto result{ClaimModelRole(
        data, state, ModelRole::SkinnedMesh, Error::DuplicateSkinnedMesh)};
    if (result.HasError()) return result;

    const auto* skeleton{context.FindEntity(data.skeleton_entity_id)};
    if (skeleton == nullptr) {
      return ComponentCheckResult::Err(
          {.error = Error::InvalidSkeletonReference,
           .detail = "skeleton entity does not exist"});
    }

    if (skeleton->skeleton_asset == nullptr) {
      return ComponentCheckResult::Err(
          {.error = Error::InvalidSkeletonReference,
           .detail = "referenced entity has no skeleton"});
    }

    if (*skeleton->skeleton_asset != data.asset_path) {
      return ComponentCheckResult::Err(
          {.error = Error::InvalidSkeletonReference,
           .detail = "skinned mesh and skeleton use different assets"});
    }

    return ComponentCheckResult::Ok();
  }

  ComponentCheckResult Check(
      const SceneAnimation& data, SceneEntityState& state) {
    if (state.has_animation) {
      return ComponentCheckResult::Err({.error = Error::DuplicateAnimation});
    }

    if (state.skeleton_asset == nullptr) {
      return ComponentCheckResult::Err(
          {.error = Error::InvalidAnimation,
           .detail = "animation owner has no skeleton"});
    }

    if (*state.skeleton_asset != data.asset_path) {
      return ComponentCheckResult::Err(
          {.error = Error::InvalidAnimation,
           .detail = "animation and skeleton use different assets"});
    }

    state.has_animation = true;
    return ValidateProperties(data, Error::InvalidAnimation);
  }

  ComponentCheckResult Check(const SceneLight& data, SceneEntityState& state) {
    if (state.has_light) {
      return ComponentCheckResult::Err({.error = Error::DuplicateLight});
    }

    state.has_light = true;
    return ValidateProperties(data, Error::InvalidLight);
  }

  ComponentCheckResult Check(const SceneCamera& data, SceneEntityState& state) {
    if (state.has_camera) {
      return ComponentCheckResult::Err({.error = Error::DuplicateCamera});
    }

    state.has_camera = true;
    const auto result{ValidateProperties(data, Error::InvalidCamera)};
    if (result.HasError()) return result;
    if (!internal::ClaimMainCamera(data, has_main)) {
      return ComponentCheckResult::Err({.error = Error::MultipleMainCameras});
    }

    return ComponentCheckResult::Ok();
  }
};

}  // namespace

namespace internal {
bool HasUnitRotation(const SceneTransform& transform) {
  // ToRotationMatrix assumes a unit quaternion. A non-unit input can
  // stretch the transformed axes even when the authored scale is identity.
  constexpr f32 kSquaredLengthTolerance{0.001f};
  const auto& rotation{transform.rotation};
  return math::AreNearlyEqual(
      math::Dot(rotation, rotation), 1.0f, kSquaredLengthTolerance);
}

bool ClaimMainCamera(const SceneCamera& camera, bool& has_main) {
  if (!camera.is_main) return true;
  if (has_main) return false;
  has_main = true;
  return true;
}
}  // namespace internal

bool IsValidScenePlayback(f32 speed, SceneLoopMode loop_mode) {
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
  COMET_ASSERT(
      scratch_allocator != nullptr, "scene::ValidateSceneDocument",
      "scratch allocator is null");

  internal::SceneEntityIndexMap entity_indices{scratch_allocator};
  return internal::ValidateAndIndex(
      document, entity_indices, nullptr, diagnostic);
}

namespace internal {
SceneValidationResult ValidateAndIndex(
    const SceneDocument& document, SceneEntityIndexMap& entity_indices,
    Array<u32>* parent_first_order, prism::ValidationDiagnostic* diagnostic) {
  if (diagnostic != nullptr) diagnostic->Clear();

  auto result{ValidateDocumentLimits(document)};
  if (result.HasError()) return result;

  SceneValidationContext context{entity_indices, parent_first_order};
  result = context.IndexEntities(document);
  if (result.HasError()) return result;

  result = context.ValidateHierarchy(document);
  if (result.HasError()) return result;

  ComponentValidator validator{.context = context, .diagnostic = diagnostic};
  return validator.ValidateComponents(document);
}
}  // namespace internal
}  // namespace scene
}  // namespace comet
