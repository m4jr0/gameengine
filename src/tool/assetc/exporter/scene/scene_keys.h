// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_KEYS_H_
#define COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_KEYS_H_

#include "comet/core/primitive.h"

namespace comet {
namespace tool {
namespace assetc {
namespace scene_key {
inline constexpr schar kVersion[]{"version"};
inline constexpr schar kName[]{"name"};
inline constexpr schar kEntities[]{"entities"};
inline constexpr schar kSchemas[]{"schemas"};
inline constexpr schar kId[]{"id"};
inline constexpr schar kParent[]{"parent"};
inline constexpr schar kComponents[]{"components"};
inline constexpr schar kPrefab[]{"prefab"};
inline constexpr schar kOverrides[]{"overrides"};
inline constexpr schar kEntityIds[]{"entity_ids"};

inline constexpr schar kTransform[]{"comet.scene.Transform"};
inline constexpr schar kStaticModel[]{"comet.scene.StaticModel"};
inline constexpr schar kMesh[]{"comet.scene.Mesh"};
inline constexpr schar kSkeleton[]{"comet.scene.Skeleton"};
inline constexpr schar kSkinnedMesh[]{"comet.scene.SkinnedMesh"};
inline constexpr schar kAnimation[]{"comet.scene.Animation"};
inline constexpr schar kLight[]{"comet.scene.Light"};
inline constexpr schar kCamera[]{"comet.scene.Camera"};
}  // namespace scene_key
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_KEYS_H_
