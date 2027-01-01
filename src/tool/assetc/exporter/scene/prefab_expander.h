// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_SCENE_PREFAB_EXPANDER_H_
#define COMET_TOOL_ASSETC_EXPORTER_SCENE_PREFAB_EXPANDER_H_

// External. ///////////////////////////////////////////////////////////////////
#include "nlohmann/json_fwd.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/string/tstring.h"

namespace comet {
namespace tool {
namespace assetc {
class ExporterRegistry;

// Expand a scene or prefab into a flat authoring document before cooking.
[[nodiscard]] bool ExpandPrefabs(
    CTStringView path, const TString& root, bool is_prefab,
    const ExporterRegistry& exporters, memory::Allocator* allocator,
    nlohmann::json& dependencies, nlohmann::json& document);
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_SCENE_PREFAB_EXPANDER_H_
