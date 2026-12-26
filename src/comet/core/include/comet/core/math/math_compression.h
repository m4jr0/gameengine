// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_MATH_COMPRESSION_H_
#define COMET_CORE_MATH_COMPRESSION_H_

// External. ///////////////////////////////////////////////////////////////////
#include "glm/gtc/packing.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/math/vector.h"

namespace comet {
namespace math {
[[nodiscard]] inline u16 PackHalf(f32 value) {
  return glm::packHalf1x16(value);
}

[[nodiscard]] inline f32 UnpackHalf(u16 value) {
  return glm::unpackHalf1x16(value);
}

void CompressVec2Rl(const Vec2& vec, u32 bit_count, u32& out_x, u32& out_y);
void CompressVec2Rl(const Vec2& vec, f32 min, f32 max, u32 bit_count,
                    u32& out_x, u32& out_y);
void CompressVec3Rl(const Vec3& vec, u32 bit_count, u32& out_x, u32& out_y,
                    u32& out_z);
void CompressVec3Rl(const Vec3& vec, f32 min, f32 max, u32 bit_count,
                    u32& out_x, u32& out_y, u32& out_z);
void CompressVec4Rl(const Vec4& vec, u32 bit_count, u32& out_x, u32& out_y,
                    u32& out_z, u32& out_w);
void CompressVec4Rl(const Vec4& vec, f32 min, f32 max, u32 bit_count,
                    u32& out_x, u32& out_y, u32& out_z, u32& out_w);

Vec2 DecompressVec2Rl(u16 x, u16 y, u32 bit_count);
Vec2 DecompressVec2Rl(u16 x, u16 y, f32 min, f32 max, u32 bit_count);
Vec3 DecompressVec3Rl(u16 x, u16 y, u16 z, u32 bit_count);
Vec3 DecompressVec3Rl(u16 x, u16 y, u16 z, f32 min, f32 max, u32 bit_count);
Vec4 DecompressVec4Rl(u16 x, u16 y, u16 z, u16 w, u32 bit_count);
Vec4 DecompressVec4Rl(u16 x, u16 y, u16 z, u16 w, f32 min, f32 max,
                      u32 bit_count);
}  // namespace math
}  // namespace comet

#endif  // COMET_CORE_MATH_COMPRESSION_H_
