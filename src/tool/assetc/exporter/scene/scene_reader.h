// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_READER_H_
#define COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_READER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <set>
#include <string>

#include "nlohmann/json_fwd.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/data/scene/scene_document.h"
#include "comet/data/scene/scene_validation.h"

namespace comet {
namespace tool {
namespace assetc {
class SceneComponents;

[[nodiscard]] bool ReadSceneEntityId(
    const nlohmann::json& value, scene::SceneEntityId& id);

// Decode a flattened scene. Nested prefab checks do not collect model paths.
[[nodiscard]] bool ReadSceneDocument(
    CTStringView path, const nlohmann::json& value,
    scene::SceneDocument& document, memory::Allocator* allocator,
    std::set<std::string>* model_paths, SceneComponents& custom);

[[nodiscard]] bool ReportSceneValidationError(
    CTStringView path, const scene::SceneValidationFailure& failure,
    const prism::ValidationDiagnostic& diagnostic);
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_READER_H_
