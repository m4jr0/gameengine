// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RENDER_SHADER_TYPES_H_
#define COMET_DATA_RENDER_SHADER_TYPES_H_

#include "comet/core/essentials.h"
#include "comet/core/serialization/serialization.h"

namespace comet {
namespace render {
static constexpr auto kShaderLocalSize{256};

enum class ShaderStage : u8 { Unknown = 0, Compute, Vertex, Fragment };

constexpr auto kMaxShaderDefineNameLen{31};
constexpr auto kMaxShaderDefineValueLen{31};

enum class ShaderVariableType : u8 {
  Unknown = 0,
  B32,
  S32,
  U32,
  F32,
  F64,
  B32Vec2,
  B32Vec3,
  B32Vec4,
  S32Vec2,
  S32Vec3,
  S32Vec4,
  U32Vec2,
  U32Vec3,
  U32Vec4,
  Vec2,
  Vec3,
  Vec4,
  F64Vec2,
  F64Vec3,
  F64Vec4,
  Mat2x2,
  Mat2x3,
  Mat2x4,
  Mat3x2,
  Mat3x3,
  Mat3x4,
  Mat4x2,
  Mat4x3,
  Mat4x4,
  Sampler,
  Image,
  Atomic
};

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

enum class ShaderBindingType : u8 {
  Unknown = 0,
  UniformBuffer,
  StorageBuffer,
  CombinedImageSampler,
  SampledImage,
  Sampler,
  StorageImage
};

enum class ShaderBindingScope : u8 {
  Unknown = 0,
  Global,
  Material,
  Pass,
  Draw
};

enum class ShaderMemoryLayout : u8 { Unknown = 0, Std140, Std430, Packed };

constexpr auto kShaderNameMaxLen{63};

enum class ShaderVertexLayout : u8 {
  None = 0,

  // Static meshes currently bind to the skinned layout too.
  // Joint indices / weights are simply unused by static shaders.
  SkinnedVertex,
  DebugLine
};

enum class ShaderImageBindingSemantic : u8 {
  Unknown = 0,

  // Material.
  MaterialDiffuse,
  MaterialSpecular,
  MaterialNormal,
  MaterialTextures,

  // Global / shadowing.
  MainShadowMap,
  ShadowMaps,

  // Future deferred / generic.
  GbufferAlbedo,
  GbufferNormal,
  GbufferDepth,
};

constexpr auto kMaxShaderCount{256};
constexpr auto kMaxShaderTextureMapCount{32};
// Keep a fixed, terminated buffer in memory and encode only the used prefix.
template <usize MaxLength>
struct ShaderText {
  schar data[MaxLength + 1]{};
  usize length{0};
};

using ShaderName = ShaderText<kShaderNameMaxLen>;
using ShaderDefineName = ShaderText<kMaxShaderDefineNameLen>;
using ShaderDefineValue = ShaderText<kMaxShaderDefineValueLen>;
}  // namespace render

namespace serialization {
template <usize N>
struct SerializationTraits<render::ShaderText<N>> {
  template <typename A>
  static bool Write(A& archive, const render::ShaderText<N>& text) {
    return text.length <= N &&
           Serialize(archive, static_cast<u64>(text.length)) &&
           archive.WriteBytes(text.data, text.length);
  }

  static bool Read(BinaryReader& reader, render::ShaderText<N>& text) {
    u64 length{0};
    if (!Deserialize(reader, length) || length > N) return false;
    if (!reader.ReadBytes(text.data, length)) return false;

    text.data[length] = '\0';
    text.length = static_cast<usize>(length);

    return true;
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_DATA_RENDER_SHADER_TYPES_H_
