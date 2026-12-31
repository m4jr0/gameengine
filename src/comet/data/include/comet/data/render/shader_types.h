// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RENDER_SHADER_TYPES_H_
#define COMET_DATA_RENDER_SHADER_TYPES_H_

#include "comet/core/essentials.h"
#include "comet/core/serialization/string_serialization.h"
#include "comet/core/string/fixed_text.h"

#include "comet/data/render/shader_enums.h"

namespace comet {
namespace render {
static constexpr auto kShaderLocalSize{256};

constexpr auto kMaxShaderDefineNameLen{31};
constexpr auto kMaxShaderDefineValueLen{31};

using Alignment = usize;
constexpr auto kInvalidAlignment{static_cast<Alignment>(-1)};

using ShaderVariableSize = u32;
constexpr auto kInvalidShaderVariableSize{static_cast<ShaderVariableSize>(-1)};

enum ShaderStageFlagBits {
  kShaderStageFlagBitsNone = 0x0,
  kShaderStageFlagBitsCompute = 0x1,
  kShaderStageFlagBitsVertex = 0x2,
  kShaderStageFlagBitsFragment = 0x4
};

using ShaderStageFlags = u8;

constexpr auto kShaderNameMaxLen{63};

constexpr auto kMaxShaderCount{256};
constexpr auto kMaxShaderTextureMapCount{32};

using ShaderName = FixedText<kShaderNameMaxLen>;
using ShaderDefineName = FixedText<kMaxShaderDefineNameLen>;
using ShaderDefineValue = FixedText<kMaxShaderDefineValueLen>;
}  // namespace render
}  // namespace comet

#endif  // COMET_DATA_RENDER_SHADER_TYPES_H_
