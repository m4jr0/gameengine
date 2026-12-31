// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_SHADER_UTILS_SHADER_EXPORT_UTILS_H_
#define COMET_TOOL_ASSETC_EXPORTER_SHADER_UTILS_SHADER_EXPORT_UTILS_H_

// External. ///////////////////////////////////////////////////////////////////
#include "nlohmann/json_fwd.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/memory.h"
#include "comet/data/resource/shader/shader_resource.h"

namespace comet {
namespace tool {
namespace assetc {
[[nodiscard]] bool ReadShaderDescr(
    const nlohmann::json& value, memory::Allocator* allocator,
    resource::ShaderResourceDescr& descr);
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_SHADER_UTILS_SHADER_EXPORT_UTILS_H_
