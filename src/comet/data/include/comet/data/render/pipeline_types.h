// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RENDER_PIPELINE_TYPES_H_
#define COMET_DATA_RENDER_PIPELINE_TYPES_H_

#include "comet/core/essentials.h"

#include "comet/data/render/pipeline_enums.h"

namespace comet {
namespace render {
enum class PipelineBindType : u8 { Unknown = 0, Graphics, Compute };
}  // namespace render
}  // namespace comet

#endif  // COMET_DATA_RENDER_PIPELINE_TYPES_H_
