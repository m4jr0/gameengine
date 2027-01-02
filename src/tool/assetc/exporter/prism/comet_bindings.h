// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_PRISM_COMET_BINDINGS_H_
#define COMET_TOOL_ASSETC_EXPORTER_PRISM_COMET_BINDINGS_H_

#include "comet/tool/assetc/compiler.h"

namespace comet {
namespace tool {
namespace assetc {
[[nodiscard]] bool AreCodecsCurrent(
    const internal::PrismBindings& bindings, const nlohmann::json& metadata);
void TrackCodecs(
    const internal::PrismBindings& bindings,
    const prism::schema::Registry& registry, nlohmann::json& metadata);
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_PRISM_COMET_BINDINGS_H_
