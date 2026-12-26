// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_PRISM_COMET_BINDINGS_H_
#define COMET_TOOL_ASSETC_EXPORTER_PRISM_COMET_BINDINGS_H_

#include "prism/schema/value.h"

namespace comet {
namespace tool {
namespace assetc {
[[nodiscard]] const prism::schema::ValueCodec& GetCometValueCodec();
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_PRISM_COMET_BINDINGS_H_
