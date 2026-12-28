// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/scene/scene_validation.h"
////////////////////////////////////////////////////////////////////////////////

namespace comet {
namespace scene {
const schar* SceneValidationResult::GetMessage() const noexcept {
  if (detail) return detail;
  switch (error) {
    case SceneValidationError::None:
      return "valid scene";
    case SceneValidationError::TooManyEntities:
      return "scene entity limit exceeded";
    case SceneValidationError::UnsupportedVersion:
      return "unsupported scene version";
    case SceneValidationError::InvalidEntityId:
      return "invalid entity ID";
    case SceneValidationError::DuplicateEntityId:
      return "duplicate entity ID";
    case SceneValidationError::MissingParent:
      return "parent entity does not exist";
    case SceneValidationError::CyclicHierarchy:
      return "cyclic parent hierarchy";
    case SceneValidationError::MissingComponentEntity:
      return "component owner does not exist";
    case SceneValidationError::DuplicateTransform:
      return "duplicate transform";
    case SceneValidationError::InvalidTransform:
      return "invalid transform";
    case SceneValidationError::DuplicateStaticModel:
      return "duplicate static model";
    case SceneValidationError::InvalidAssetPath:
      return "invalid asset path";
    case SceneValidationError::DuplicateMesh:
      return "duplicate mesh";
    case SceneValidationError::InvalidMeshId:
      return "invalid mesh ID";
    case SceneValidationError::InvalidSkeletonReference:
      return "skinned mesh requires a skeleton from the same asset";
    case SceneValidationError::InvalidAnimation:
      return "invalid animation";
    case SceneValidationError::DuplicateSkinnedMesh:
      return "duplicate skinned mesh";
    case SceneValidationError::DuplicateSkeleton:
      return "duplicate skeleton";
    case SceneValidationError::DuplicateAnimation:
      return "duplicate animation";
    case SceneValidationError::ConflictingGeometryComponents:
      return "conflicting geometry components";
    case SceneValidationError::DuplicateLight:
      return "duplicate light";
    case SceneValidationError::DuplicateCamera:
      return "duplicate camera";
    case SceneValidationError::InvalidLight:
      return "invalid light";
    case SceneValidationError::InvalidCamera:
      return "invalid camera";
    case SceneValidationError::MultipleMainCameras:
      return "multiple main cameras";
  }
  return "unknown scene validation error";
}
}  // namespace scene
}  // namespace comet
