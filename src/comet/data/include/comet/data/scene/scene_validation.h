// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_SCENE_SCENE_VALIDATION_H_
#define COMET_DATA_SCENE_SCENE_VALIDATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include "prism/validation.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/result.h"
#include "comet/data/scene/scene_entity_id.h"

namespace comet {
namespace memory {
class Allocator;
}  // namespace memory

namespace scene {
enum class SceneLoopMode : u8;
struct SceneDocument;
struct SceneTransform;
struct SceneLight;
struct SceneCamera;

enum class SceneValidationError : u8 {
  UnsupportedVersion = 1,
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
  TooManyEntities,
  DuplicateSkinnedMesh
};

struct SceneValidationFailure {
  SceneValidationError error{};
  SceneEntityId entity_id{kInvalidSceneEntityId};
  const schar* detail{nullptr};

  [[nodiscard]] const schar* GetMessage() const noexcept;
};

using SceneValidationResult = Result<void, SceneValidationFailure>;

[[nodiscard]] bool IsValidScenePlayback(f32 speed, SceneLoopMode loop_mode);
[[nodiscard]] inline bool IsValidScenePlayback(f32 speed, u8 loop_mode) {
  return IsValidScenePlayback(speed, static_cast<SceneLoopMode>(loop_mode));
}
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
