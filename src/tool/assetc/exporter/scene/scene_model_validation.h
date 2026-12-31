// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_MODEL_VALIDATION_H_
#define COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_MODEL_VALIDATION_H_

#include "comet/data/resource/scene/scene_resource.h"

namespace comet {
namespace tool {
namespace assetc {
struct ResourceFilesContext;

// Check authored references against source models.
[[nodiscard]] bool ResolveSceneModels(
    ResourceFilesContext& context, const TString& root,
    const TString& metadata_root, const scene::SceneDocument& document,
    resource::SceneResource& cooked);
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_MODEL_VALIDATION_H_
