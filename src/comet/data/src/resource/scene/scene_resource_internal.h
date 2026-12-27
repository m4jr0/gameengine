// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_SCENE_SCENE_RESOURCE_INTERNAL_H_
#define COMET_DATA_RESOURCE_SCENE_SCENE_RESOURCE_INTERNAL_H_

#include "comet/core/reflection/reflection.h"
#include "comet/data/resource/scene/scene_resource.h"

namespace comet {
namespace resource {
namespace internal {
// Only for freshly mapped, validated documents or after revalidating all
// published properties, IDs and camera ownership at the resource boundary.
[[nodiscard]] bool ValidateCookedLayout(
    const SceneResource& resource, memory::Allocator* scratch);

// Prism reflection enumerates sparse built-in tables in schema order.
// The entity list and game tables have their own storage and ownership rules.
template <typename Scene, typename Visit>
bool VisitSceneComponentTables(Scene& scene, Visit visit) {
  bool valid{true};

  reflection::ForEachProperty<SceneResourceData>([&](const auto& property) {
    auto& table{scene.*property.member};
    if constexpr (requires { table[0].entity_index; }) {
      valid = valid && visit(table);
    }
  });

  return valid;
}
}  // namespace internal
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_SCENE_SCENE_RESOURCE_INTERNAL_H_
