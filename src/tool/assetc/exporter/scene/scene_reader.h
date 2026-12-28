// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_READER_H_
#define COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_READER_H_

// External. ///////////////////////////////////////////////////////////////////
#include "nlohmann/json_fwd.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/data/scene/scene_document.h"
#include "comet/data/scene/scene_validation.h"
#include "exporter/prism/prism_references.h"

namespace comet {
namespace tool {
namespace assetc {
class SceneComponents;

[[nodiscard]] bool ReadSceneEntityId(
    const nlohmann::json& value, scene::SceneEntityId& id);

[[nodiscard]] bool RemapComponentReferences(
    nlohmann::json& components, const SceneComponents& custom,
    const EntityReferenceVisitor& remap);

// Decode a flattened scene. The final pass can normalize game UUIDs in
// place. Nested prefab checks preserve the source for subsequent overrides.
[[nodiscard]] bool ReadSceneDocument(
    CTStringView path, nlohmann::json& value, scene::SceneDocument& document,
    memory::Allocator* allocator, AssetReferences* inputs,
    SceneComponents& custom);

[[nodiscard]] bool ReportSceneValidationError(
    CTStringView path, const scene::SceneValidationFailure& failure,
    const prism::ValidationDiagnostic& diagnostic);
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_READER_H_
