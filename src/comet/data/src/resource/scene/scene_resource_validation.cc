// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/scene/scene_resource.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/bitset.h"
#include "comet/core/container/map.h"
#include "comet/core/math/geometry.h"
#include "comet/core/math/math_scalar.h"
#include "comet/core/string/c_string.h"
#include "comet/data/resource/model/mesh_subasset_id.h"
#include "comet/data/scene/scene_validation.h"
#include "scene_resource_internal.h"

namespace comet {
namespace resource {
bool IsValidGameComponentName(const schar* name, usize length) {
  if (!name || !length) return false;

  // This namespace belongs to Comet's built-in tables.
  constexpr schar kReservedPrefix[]{"comet.scene."};
  constexpr usize kPrefixLength{sizeof(kReservedPrefix) - 1};
  if (length >= kPrefixLength &&
      Compare(name, kReservedPrefix, kPrefixLength) == 0) {
    return false;
  }

  for (usize i{0}; i < length; ++i) {
    if (name[i] == '\0') return false;
  }

  return true;
}

namespace {
template <typename T, typename Index>
bool ValidateOwners(const Array<T>& rows, usize count, Index index) {
  if (rows.GetSize() > count) return false;

  for (usize i{0}; i < rows.GetSize(); ++i) {
    if (index(rows[i]) >= count) return false;
    if (i && index(rows[i - 1]) >= index(rows[i])) return false;
  }

  return true;
}

bool ValidateTables(const SceneResource& scene) {
  const auto count{scene.entities.GetSize()};
  const SceneComponentTable* previous{nullptr};

  for (const auto& table : scene.components) {
    const auto* name{reinterpret_cast<const schar*>(table.type_name.GetData())};
    const auto length{table.type_name.GetSize()};
    if (!IsValidGameComponentName(name, length)) return false;
    if (!ValidatePrism(table)) return false;

    // Strict lexical order makes duplicate component types impossible.
    if (previous) {
      const auto& prior{previous->type_name};
      const auto order{Compare(
          reinterpret_cast<const schar*>(prior.GetData()), name,
          math::Min(prior.GetSize(), length))};

      if (order > 0 || (order == 0 && prior.GetSize() >= length)) {
        return false;
      }
    }

    if (!ValidateOwners(
            table.entity_indices, count, [](u32 index) { return index; })) {
      return false;
    }

    previous = &table;
  }

  return internal::VisitSceneComponentTables(scene, [count](const auto& table) {
    return ValidateOwners(
        table, count, [](const auto& row) { return row.entity_index; });
  });
}

bool ValidateViews(
    const SceneResource& resource, memory::Allocator* allocator) {
  // Check authored light parameters before building world transforms.
  for (const auto& row : resource.lights) {
    if (!scene::IsValidSceneLight(row.data)) return false;
  }

  // A scene can have several cameras, but at most one main view.
  bool has_main{false};
  for (const auto& row : resource.cameras) {
    if (!scene::IsValidSceneCamera(row.data)) return false;
    if (row.data.is_main && has_main) return false;
    has_main |= row.data.is_main;
  }

  if (resource.lights.IsEmpty() && resource.cameras.IsEmpty()) {
    return true;
  }

  // A parent can invalidate an otherwise valid local light or camera pose.
  Array<math::Mat4> globals{allocator};
  globals.Reserve(resource.entities.GetSize());

  for (const auto& entry : resource.entities) {
    const auto local{math::ComposeTransform(
        entry.transform.position, entry.transform.rotation,
        entry.transform.scale)};

    globals.PushLast(
        entry.parent_index == kSceneRootIndex
            ? local
            : globals[entry.parent_index] * local);
  }

  // Lights need a usable direction, cameras need a full rotation basis.
  for (const auto& entry : resource.lights) {
    if (!math::HasValidForwardAxis(globals[entry.entity_index])) {
      return false;
    }
  }

  for (const auto& entry : resource.cameras) {
    if (!math::HasProperRotationBasis(globals[entry.entity_index])) {
      return false;
    }
  }

  return true;
}
}  // namespace

bool ValidateSceneResource(
    const SceneResource& resource, memory::Allocator* allocator) {
  if (!allocator) return false;
  const auto& entities{resource.entities};
  const auto count{entities.GetSize()};
  if (count > kMaxSceneEntityCount) return false;

  Map<scene::SceneEntityId, bool> ids{allocator};
  if (count) ids.Reserve(count);

  for (usize i{0}; i < count; ++i) {
    const auto& entity{entities[i]};

    if ((entity.parent_index != kSceneRootIndex && entity.parent_index >= i) ||
        !scene::IsValid(entity.id) ||
        ids.TryGet(entity.id) ||
        !scene::IsValidSceneTransform(entity.transform)) {
      return false;
    }

    ids.Set(entity.id, true);
  }

  if (!ValidateTables(resource)) return false;

  // Geometry roles are mutually exclusive. Animation belongs to a skeleton,
  // and a mesh can reference any skeleton, including a later entity.
  auto occupied{Bitset::WithSize(allocator, count)};

  const auto claim{[&](u32 index) {
    if (occupied.Test(index)) return false;
    occupied.Set(index);
    return true;
  }};

  for (const auto& row : resource.static_models) {
    if (!claim(row.entity_index) || !row.model_id) return false;
  }

  for (const auto& row : resource.meshes) {
    if (!claim(row.entity_index) ||
        !row.model_id ||
        !IsValidMeshSubassetId(row.mesh_id)) {
      return false;
    }
  }

  for (const auto& row : resource.skeletons) {
    if (!claim(row.entity_index) || !row.skeleton_id) return false;
  }

  for (const auto& row : resource.skinned_meshes) {
    if (!claim(row.entity_index) ||
        !row.model_id ||
        !IsValidMeshSubassetId(row.mesh_id) ||
        !FindSceneComponent(resource.skeletons, row.skeleton_index)) {
      return false;
    }
  }

  for (const auto& row : resource.animations) {
    if (!FindSceneComponent(resource.skeletons, row.entity_index) ||
        !row.clip_id ||
        !ValidatePrism(row)) {
      return false;
    }
  }

  return ValidateViews(resource, allocator);
}
}  // namespace resource
}  // namespace comet
