// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/scene/scene_resource.h"
////////////////////////////////////////////////////////////////////////////////

#include "../../scene/scene_validation_internal.h"
#include "comet/core/container/bitset.h"
#include "comet/core/container/hash_set.h"
#include "comet/core/math/geometry.h"
#include "comet/core/string/c_string.h"
#include "comet/data/resource/model/mesh_subasset_id.h"
#include "comet/data/scene/scene_validation.h"
#include "scene_resource_internal.h"

namespace comet {
namespace resource {
namespace {
constexpr schar kBuiltInPrefix[]{"comet.scene."};
constexpr usize kBuiltInPrefixLength{sizeof(kBuiltInPrefix) - 1};
}  // namespace

bool IsValidGameComponentName(const schar* name, usize length) {
  if (!name || !length) return false;

  if (length >= kBuiltInPrefixLength &&
      Compare(name, kBuiltInPrefix, kBuiltInPrefixLength) == 0) {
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
  ResourceTypeName previous{};

  for (const auto& table : scene.components) {
    const auto name{GetComponentName(table)};
    if (!IsValidGameComponentName(name.data(), name.size())) return false;

    // Strict lexical order makes duplicate component types impossible.
    if (!previous.empty() &&
        Compare(previous.data(), previous.size(), name.data(), name.size()) >= 0) {
      return false;
    }

    if (!ValidateOwners(
            table.entity_indices, count, [](u32 index) { return index; })) {
      return false;
    }

    previous = name;
  }

  return internal::VisitSceneComponentTables(scene, [count](const auto& table) {
    return ValidateOwners(
        table, count, [](const auto& row) { return row.entity_index; });
  });
}

bool ValidateViewPoses(
    const SceneResource& resource, memory::Allocator* scratch) {
  if (resource.lights.IsEmpty() && resource.cameras.IsEmpty()) return true;

  // Parent and owner indices have already been checked. Mark only paths to
  // views, stopping as soon as two paths meet. Most meshes need no matrix.
  Array<u32> slots{scratch};
  slots.Resize(resource.entities.GetSize());
  usize matrix_count{0};
  const auto mark_path{[&](u32 index) {
    while (index != kSceneRootIndex && !slots[index]) {
      slots[index] = 1;
      ++matrix_count;
      index = resource.entities[index].parent_index;
    }
  }};
  for (const auto& light : resource.lights) mark_path(light.entity_index);
  for (const auto& camera : resource.cameras) mark_path(camera.entity_index);

  // Parent-first order lets each mark become the computed matrix's slot.
  auto globals{Array<math::Mat4>::WithCapacity(scratch, matrix_count)};
  for (usize i{0}; i < slots.GetSize(); ++i) {
    if (!slots[i]) continue;
    const auto& entry{resource.entities[i]};
    const auto& transform{entry.transform};
    const auto local{math::ComposeTransform(
        transform.position, transform.rotation, transform.scale)};
    slots[i] = static_cast<u32>(globals.GetSize());
    globals.PushLast(
        entry.parent_index == kSceneRootIndex
            ? local
            : globals[slots[entry.parent_index]] * local);
  }

  for (const auto& light : resource.lights) {
    if (!math::HasValidForwardAxis(globals[slots[light.entity_index]]))
      return false;
  }
  for (const auto& camera : resource.cameras) {
    if (!math::HasProperRotationBasis(globals[slots[camera.entity_index]]))
      return false;
  }
  return true;
}

bool ValidateEntities(
    const SceneResource& resource, memory::Allocator* scratch) {
  const auto count{resource.entities.GetSize()};
  HashSet<scene::SceneEntityId> ids{scratch};
  if (count) ids.Reserve(count);
  for (const auto& entity : resource.entities) {
    if (!scene::IsValid(entity.id)) return false;
    if (!scene::internal::HasUnitRotation(entity.transform)) return false;
    ids.Add(entity.id);
  }
  return ids.GetEntryCount() == count;
}

bool ValidateGeometry(
    const SceneResource& resource, memory::Allocator* scratch) {
  if (resource.static_models.IsEmpty() &&
      resource.meshes.IsEmpty() &&
      resource.skeletons.IsEmpty() &&
      resource.skinned_meshes.IsEmpty())
    return resource.animations.IsEmpty();

  // Geometry roles are mutually exclusive. Animation belongs to a skeleton,
  // and a mesh can reference any skeleton, including a later entity.
  auto occupied{Bitset::WithSize(scratch, resource.entities.GetSize())};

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
        !row.clip_id) {
      return false;
    }
  }

  return true;
}
}  // namespace

bool internal::ValidateCookedLayout(
    const SceneResource& resource, memory::Allocator* scratch) {
  for (usize i{0}; i < resource.entities.GetSize(); ++i) {
    const auto parent{resource.entities[i].parent_index};
    if (parent != kSceneRootIndex && parent >= i) return false;
  }
  if (!ValidateTables(resource)) return false;
  if (!ValidateGeometry(resource, scratch)) return false;
  return ValidateViewPoses(resource, scratch);
}

bool ValidateSceneResource(
    const SceneResource& resource, memory::Allocator* scratch_allocator) {
  if (!scratch_allocator || resource.entities.GetSize() > kMaxSceneEntityCount)
    return false;

  // At public boundaries rows may have changed since cooking. Prism walks
  // the complete data record, including nested views and game table metadata.
  if (!ValidatePrism(static_cast<const SceneResourceData&>(resource)))
    return false;
  if (!ValidateEntities(resource, scratch_allocator)) return false;

  bool has_main{false};
  for (const auto& row : resource.cameras) {
    if (!scene::internal::ClaimMainCamera(row.data, has_main)) return false;
  }
  return internal::ValidateCookedLayout(resource, scratch_allocator);
}
}  // namespace resource
}  // namespace comet
