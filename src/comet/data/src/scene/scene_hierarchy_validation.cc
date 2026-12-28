// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "scene_validation_internal.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/data/scene/scene_document.h"

namespace comet {
namespace scene {
namespace internal {
using Error = SceneValidationError;

SceneValidationResult SceneValidationContext::IndexEntities(
    const SceneDocument& document) {
  if (!document.entities.IsEmpty()) {
    entity_indices_.Reserve(document.entities.GetSize());
  }

  for (u32 i{0}; i < document.entities.GetSize(); ++i) {
    const auto id{document.entities[i].id};

    if (!IsValid(id)) {
      return SceneValidationResult::Err(
          {.error = Error::InvalidEntityId, .entity_id = id});
    }

    if (entity_indices_.TryGet(id) != nullptr) {
      return SceneValidationResult::Err(
          {.error = Error::DuplicateEntityId, .entity_id = id});
    }

    entity_indices_.Set(id, i);
  }

  states_.Resize(document.entities.GetSize());
  return SceneValidationResult::Ok();
}

SceneValidationResult SceneValidationContext::ValidateHierarchy(
    const SceneDocument& document) {
  const auto result{ResolveParents(document)};
  if (result.HasError()) return result;

  return OrderAncestors(document);
}

SceneValidationResult SceneValidationContext::ResolveParents(
    const SceneDocument& document) {
  for (usize i{0}; i < document.entities.GetSize(); ++i) {
    const auto& entity{document.entities[i]};

    if (!IsValid(entity.parent_id)) continue;

    const auto* parent_index{entity_indices_.TryGet(entity.parent_id)};

    if (parent_index == nullptr) {
      return SceneValidationResult::Err(
          {.error = Error::MissingParent, .entity_id = entity.id});
    }

    states_[i].parent_index = *parent_index;
  }

  return SceneValidationResult::Ok();
}

SceneValidationResult SceneValidationContext::OrderAncestors(
    const SceneDocument& document) {
  if (parent_first_order_ != nullptr) {
    parent_first_order_->Resize(states_.GetSize());
  }

  // Count across all chains. Each new chain reserves the next output slots.
  usize discovered_count{0};
  for (usize i{0}; i < states_.GetSize(); ++i) {
    if (states_[i].visit == VisitState::Visited) continue;

    // Step 1: follow parent links until we reach a root or a known ancestor.
    auto index{i};
    while (index != kNoParent &&
           states_[index].visit == VisitState::Unvisited) {
      auto& state{states_[index]};
      state.visit = VisitState::Visiting;
      ++discovered_count;
      index = state.parent_index;
    }

    // Case: a parent points back into this chain.
    if (index != kNoParent && states_[index].visit == VisitState::Visiting) {
      return SceneValidationResult::Err({
          .error = Error::CyclicHierarchy,
          .entity_id = document.entities[index].id,
      });
    }

    // Step 2: finish the chain and fill any reserved output slots backwards.
    // For Hand (0) -> Arm (1) -> Body (2), write [2, 1, 0].
    // A second child of Arm only appends its own index because Arm is already
    // visited.
    index = i;
    auto write_cursor{discovered_count};
    while (index != kNoParent && states_[index].visit == VisitState::Visiting) {
      auto& state{states_[index]};

      if (parent_first_order_ != nullptr) {
        (*parent_first_order_)[--write_cursor] = static_cast<u32>(index);
      }

      state.visit = VisitState::Visited;
      index = state.parent_index;
    }
  }

  return SceneValidationResult::Ok();
}
}  // namespace internal
}  // namespace scene
}  // namespace comet
