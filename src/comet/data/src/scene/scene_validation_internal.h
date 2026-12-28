// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_SRC_SCENE_SCENE_VALIDATION_INTERNAL_H_
#define COMET_DATA_SRC_SCENE_SCENE_VALIDATION_INTERNAL_H_

#include "comet/core/container/array.h"
#include "comet/core/container/map.h"
#include "comet/core/string/tstring.h"
#include "comet/data/scene/scene_validation.h"

namespace comet {
namespace scene {
namespace internal {
using SceneEntityIndexMap = Map<SceneEntityId, u32>;

enum class VisitState : u8 { Unvisited = 0, Visiting, Visited };
inline constexpr u32 kNoParent{kU32Max};

// An entity can have at most one model role. Other components are independent
// except that an animation requires a skeleton on the same entity.
//
// Allowed                      Rejected
// Transform + StaticModel      StaticModel + Mesh
// Transform + Mesh             Skeleton + SkinnedMesh
// Skeleton + Animation         Mesh + SkinnedMesh
// Mesh + Light                 Mesh + Mesh
enum class ModelRole : u8 { None, StaticModel, Mesh, Skeleton, SkinnedMesh };

// Temporary facts about one document row. The document owns the asset path.
struct SceneEntityState {
  const TString* skeleton_asset{nullptr};
  u32 parent_index{kNoParent};
  VisitState visit{VisitState::Unvisited};
  ModelRole model_role{ModelRole::None};
  bool has_transform : 1 {false};
  bool has_animation : 1 {false};
  bool has_light : 1 {false};
  bool has_camera : 1 {false};
};

// The caller retains the ID map and optional order for cooking. Per-entity
// validation state is released as soon as validation returns.
class SceneValidationContext {
 public:
  SceneValidationContext(
      SceneEntityIndexMap& entity_indices, Array<u32>* parent_first_order)
      : entity_indices_{entity_indices},
        states_{entity_indices.GetAllocator()},
        parent_first_order_{parent_first_order} {}

  [[nodiscard]] SceneValidationResult IndexEntities(
      const SceneDocument& document);
  [[nodiscard]] SceneValidationResult ValidateHierarchy(
      const SceneDocument& document);

  [[nodiscard]] SceneEntityState* FindEntity(SceneEntityId id) {
    const auto* index{entity_indices_.TryGet(id)};
    return index == nullptr ? nullptr : &states_[*index];
  }

 private:
  [[nodiscard]] SceneValidationResult ResolveParents(
      const SceneDocument& document);
  [[nodiscard]] SceneValidationResult OrderAncestors(
      const SceneDocument& document);

  SceneEntityIndexMap& entity_indices_;
  Array<SceneEntityState> states_;
  Array<u32>* parent_first_order_;
};

[[nodiscard]] bool HasUnitRotation(const SceneTransform& transform);
[[nodiscard]] bool ClaimMainCamera(const SceneCamera& camera, bool& has_main);

[[nodiscard]] SceneValidationResult ValidateAndIndex(
    const SceneDocument& document, SceneEntityIndexMap& entity_indices,
    Array<u32>* parent_first_order, prism::ValidationDiagnostic* diagnostic);
}  // namespace internal
}  // namespace scene
}  // namespace comet

#endif  // COMET_DATA_SRC_SCENE_SCENE_VALIDATION_INTERNAL_H_
