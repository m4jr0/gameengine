// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_SCENE_SCENE_VALIDATION_H_
#define COMET_DATA_SCENE_SCENE_VALIDATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include "prism/validation.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/data/scene/scene_entity_id.h"

namespace comet {
namespace memory {
class Allocator;
}  // namespace memory

namespace scene {
struct SceneDocument;
struct SceneTransform;
struct SceneLight;
struct SceneCamera;

enum class SceneValidationError : u8 {
  None = 0,
  UnsupportedVersion,
  InvalidEntityId,
  DuplicateEntityId,
  MissingParent,
  CyclicHierarchy,
  MissingComponentEntity,
  DuplicateTransform,
  InvalidTransform,
  DuplicateStaticModel,
  InvalidAssetPath,
  DuplicateMesh,
  InvalidMeshId,
  InvalidSkeletonReference,
  InvalidAnimation,
  DuplicateSkeleton,
  DuplicateAnimation,
  ConflictingGeometryComponents,
  DuplicateLight,
  DuplicateCamera,
  InvalidLight,
  InvalidCamera,
  MultipleMainCameras,
  TooManyEntities
};

struct SceneValidationResult {
  SceneValidationError error{SceneValidationError::None};
  SceneEntityId entity_id{kInvalidSceneEntityId};
  // A generated property name or a more specific rule, both static strings.
  const schar* detail{nullptr};

  [[nodiscard]] const schar* GetMessage() const noexcept;

  constexpr bool IsValid() const noexcept {
    return error == SceneValidationError::None;
  }
};

[[nodiscard]] bool IsValidScenePlayback(f32 speed, u8 loop_mode);
[[nodiscard]] bool IsValidSceneLight(const SceneLight& data);
[[nodiscard]] bool IsValidSceneCamera(const SceneCamera& data);
[[nodiscard]] bool IsValidSceneTransform(const SceneTransform& data);

// Validate an authoring document without instantiating or mutating it.
[[nodiscard]] SceneValidationResult ValidateSceneDocument(
    const SceneDocument& document, memory::Allocator* scratch_allocator,
    prism::ValidationDiagnostic* diagnostic = nullptr);
}  // namespace scene
}  // namespace comet

#endif  // COMET_DATA_SCENE_SCENE_VALIDATION_H_
