// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_MODEL_MESH_IDENTITY_H_
#define COMET_TOOL_ASSETC_EXPORTER_MODEL_MESH_IDENTITY_H_

// External. ///////////////////////////////////////////////////////////////////
#include "assimp/scene.h"
////////////////////////////////////////////////////////////////////////////////

#include "asset.h"

namespace comet {
namespace tool {
namespace assetc {
// Both exporters use the same assignment, regardless of traversal order.
// Only a successful model export publishes the updated metadata.
[[nodiscard]] bool ResolveMeshIds(const aiScene& scene,
                                  nlohmann::json& metadata, Array<u32>& ids);
}  // namespace assetc
}  // namespace tool
}  // namespace comet
#endif  // COMET_TOOL_ASSETC_EXPORTER_MODEL_MESH_IDENTITY_H_
