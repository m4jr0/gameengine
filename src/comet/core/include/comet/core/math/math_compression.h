// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_MATH_COMPRESSION_H_
#define COMET_CORE_MATH_COMPRESSION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <bit>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/math/vector.h"

namespace comet {
namespace math {
// IEEE binary16 has a 5-bit exponent and 10 stored fraction bits.
// Preserve the cooked pose format's nearest rounding, ties away from zero.
[[nodiscard]] constexpr u16 PackHalf(f32 value) noexcept {
  constexpr u32 kDiscardedBits{23 - 10};
  constexpr u32 kBiasDelta{127 - 15};
  const auto bits{std::bit_cast<u32>(value)};
  const auto sign{(bits >> 16) & 0x8000u};
  const auto exponent{(bits >> 23) & 0xffu};
  const auto fraction{bits & 0x7fffffu};

  if (exponent == 0xffu && fraction) {
    // Preserve the high payload bits, keeping NaNs distinct from infinity.
    const auto payload{fraction >> kDiscardedBits};
    return static_cast<u16>(sign | 0x7c00u | (payload ? payload : 1u));
  }

  if (exponent >= kBiasDelta + 31) return static_cast<u16>(sign | 0x7c00u);

  if (exponent <= kBiasDelta) {
    // Subnormal halves have a fixed step of 2^-24.
    if (exponent < 127 - 25) return static_cast<u16>(sign);
    const auto shift{kDiscardedBits + 1 + kBiasDelta - exponent};
    const auto mantissa{0x800000u | fraction};
    const auto rounded{(mantissa + (1u << (shift - 1))) >> shift};
    return static_cast<u16>(sign | rounded);
  }

  const auto magnitude{(exponent - kBiasDelta) << 10};
  const auto rounded{(fraction + (1u << (kDiscardedBits - 1))) >>
                     kDiscardedBits};
  return static_cast<u16>(sign | (magnitude + rounded));
}

[[nodiscard]] constexpr f32 UnpackHalf(u16 value) noexcept {
  const auto sign{static_cast<u32>(value & 0x8000u) << 16};
  const auto exponent{(value >> 10) & 0x1fu};
  const auto fraction{value & 0x3ffu};

  if (!exponent) {
    const auto magnitude{static_cast<f32>(fraction) * 0x1p-24f};
    return sign ? -magnitude : magnitude;
  }

  const auto biased{exponent == 31 ? 255u : exponent + (127 - 15)};
  return std::bit_cast<f32>(sign | (biased << 23) | (fraction << 13));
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
