// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_SRC_SCENE_SCENE_VALIDATION_INTERNAL_H_
#define COMET_DATA_SRC_SCENE_SCENE_VALIDATION_INTERNAL_H_

#include "comet/core/container/array.h"
#include "comet/core/container/map.h"
#include "comet/data/scene/scene_validation.h"

namespace comet {
namespace scene {
namespace internal {
using EntityIndices = Map<SceneEntityId, u32>;

// Scene invariants in addition to the generated property constraints.
[[nodiscard]] bool HasUnitRotation(const SceneTransform& transform);
[[nodiscard]] bool ClaimMainCamera(const SceneCamera& camera, bool& has_main);

// Keep the validated source indices and parent-first order local to one cook.
[[nodiscard]] SceneValidationResult ValidateAndIndex(
    const SceneDocument& document, EntityIndices& indices,
    Array<u32>* parent_first, prism::ValidationDiagnostic* diagnostic);
}  // namespace internal
}  // namespace scene
}  // namespace comet

#endif  // COMET_DATA_SRC_SCENE_SCENE_VALIDATION_INTERNAL_H_
