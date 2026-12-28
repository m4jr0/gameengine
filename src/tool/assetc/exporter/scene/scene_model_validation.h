// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_MODEL_VALIDATION_H_
#define COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_MODEL_VALIDATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <set>
#include <string>
////////////////////////////////////////////////////////////////////////////////

#include "comet/data/scene/scene_document.h"

namespace comet {
namespace tool {
namespace assetc {
struct ResourceFilesContext;

// Track dependencies and check authored references against source models.
[[nodiscard]] bool ValidateSceneModels(
    ResourceFilesContext& context, const TString& root,
    const TString& metadata_root, const scene::SceneDocument& document,
    const std::set<std::string>& paths);
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_MODEL_VALIDATION_H_
