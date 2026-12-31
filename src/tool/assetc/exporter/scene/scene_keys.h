// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_KEYS_H_
#define COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_KEYS_H_

#include "comet/core/primitive.h"
#include "comet/core/reflection/reflection.h"
#include "comet/data/scene/scene_document.h"

namespace comet {
namespace tool {
namespace assetc {
namespace scene_key {
inline constexpr auto* kVersion{
    reflection::FindAuthoredName(&scene::SceneDocument::version)};
inline constexpr auto* kDocumentName{
    reflection::FindAuthoredName(&scene::SceneDocument::name)};
inline constexpr auto* kEntities{
    reflection::FindAuthoredName(&scene::SceneDocument::entities)};
inline constexpr auto* kEntityName{
    reflection::FindAuthoredName(&scene::SceneEntity::name)};
inline constexpr auto* kId{
    reflection::FindAuthoredName(&scene::SceneEntity::id)};
inline constexpr auto* kParent{
    reflection::FindAuthoredName(&scene::SceneEntity::parent_id)};

// The source format groups components by entity and supports prefab expansion.
inline constexpr schar kSchemas[]{"schemas"};
inline constexpr schar kComponents[]{"components"};
inline constexpr schar kPrefab[]{"prefab"};
inline constexpr schar kOverrides[]{"overrides"};
inline constexpr schar kEntityIds[]{"entity_ids"};
}  // namespace scene_key
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_KEYS_H_
