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
namespace internal {
namespace half {
// IEEE binary16 stores a sign, a 5-bit exponent and a 10-bit fraction.
inline constexpr u32 kHalfFractionBits{10};
inline constexpr u32 kHalfBias{15};
inline constexpr u32 kHalfSignMask{0x8000u};
inline constexpr u32 kHalfExponentMask{0x1fu};
inline constexpr u32 kHalfFractionMask{0x3ffu};
inline constexpr u32 kHalfInfinity{kHalfExponentMask << kHalfFractionBits};
inline constexpr f32 kSubnormalStep{0x1p-24f};

// IEEE binary32 stores a sign, an 8-bit exponent and a 23-bit fraction.
inline constexpr u32 kFloatFractionBits{23};
inline constexpr u32 kFloatBias{127};
inline constexpr u32 kFloatExponentMask{0xffu};
inline constexpr u32 kFloatFractionMask{0x7fffffu};
inline constexpr u32 kImplicitBit{1u << kFloatFractionBits};

inline constexpr u32 kSignShift{16};
inline constexpr u32 kDiscardedBits{kFloatFractionBits - kHalfFractionBits};
inline constexpr u32 kBiasDelta{kFloatBias - kHalfBias};

// Round the unsigned magnitude to nearest. Adding half a step before the
// shift preserves the cooked pose format's ties away from zero.
[[nodiscard]] constexpr u32 RoundMagnitude(u32 value, u32 shift) noexcept {
  return (value + (1u << (shift - 1))) >> shift;
}
}  // namespace half
}  // namespace internal

[[nodiscard]] constexpr u16 PackHalf(f32 value) noexcept {
  using namespace internal::half;
  const auto bits{std::bit_cast<u32>(value)};
  const auto sign{(bits >> kSignShift) & kHalfSignMask};
  const auto exponent{(bits >> kFloatFractionBits) & kFloatExponentMask};
  const auto fraction{bits & kFloatFractionMask};

  if (exponent == kFloatExponentMask && fraction) {
    // Preserve the high payload bits, keeping NaNs distinct from infinity.
    const auto payload{fraction >> kDiscardedBits};
    return static_cast<u16>(sign | kHalfInfinity | (payload ? payload : 1u));
  }

  if (exponent >= kBiasDelta + kHalfExponentMask) {
    return static_cast<u16>(sign | kHalfInfinity);
  }

  if (exponent <= kBiasDelta) {
    // Below half a subnormal step (2^-25), round to signed zero.
    constexpr u32 kMinRoundingExponent{kBiasDelta - kHalfFractionBits};
    if (exponent < kMinRoundingExponent) return static_cast<u16>(sign);

    // Restore the implicit leading bit and align it to the fixed 2^-24 step.
    const auto shift{kDiscardedBits + 1 + kBiasDelta - exponent};
    const auto rounded{RoundMagnitude(kImplicitBit | fraction, shift)};
    return static_cast<u16>(sign | rounded);
  }

  const auto magnitude{(exponent - kBiasDelta) << kHalfFractionBits};
  const auto rounded{RoundMagnitude(fraction, kDiscardedBits)};
  // Addition carries a rounded fraction into the next exponent.
  return static_cast<u16>(sign | (magnitude + rounded));
}

[[nodiscard]] constexpr f32 UnpackHalf(u16 value) noexcept {
  using namespace internal::half;
  const auto sign{(value & kHalfSignMask) << kSignShift};
  const auto exponent{(value >> kHalfFractionBits) & kHalfExponentMask};
  const auto fraction{value & kHalfFractionMask};

  if (!exponent) {
    const auto magnitude{static_cast<f32>(fraction) * kSubnormalStep};
    return sign ? -magnitude : magnitude;
  }

  // Map the reserved exponent for infinities and NaNs without rebiasing it.
  const auto biased{exponent == kHalfExponentMask ? kFloatExponentMask
                                                  : exponent + kBiasDelta};
  return std::bit_cast<f32>(
      sign | (biased << kFloatFractionBits) | (fraction << kDiscardedBits));
}

void CompressVec2Rl(const Vec2& vec, u32 bit_count, u32& out_x, u32& out_y);
void CompressVec2Rl(
    const Vec2& vec, f32 min, f32 max, u32 bit_count, u32& out_x, u32& out_y);
void CompressVec3Rl(
    const Vec3& vec, u32 bit_count, u32& out_x, u32& out_y, u32& out_z);
void CompressVec3Rl(
    const Vec3& vec, f32 min, f32 max, u32 bit_count, u32& out_x, u32& out_y,
    u32& out_z);
void CompressVec4Rl(
    const Vec4& vec, u32 bit_count, u32& out_x, u32& out_y, u32& out_z,
    u32& out_w);
void CompressVec4Rl(
    const Vec4& vec, f32 min, f32 max, u32 bit_count, u32& out_x, u32& out_y,
    u32& out_z, u32& out_w);

Vec2 DecompressVec2Rl(u16 x, u16 y, u32 bit_count);
Vec2 DecompressVec2Rl(u16 x, u16 y, f32 min, f32 max, u32 bit_count);
Vec3 DecompressVec3Rl(u16 x, u16 y, u16 z, u32 bit_count);
Vec3 DecompressVec3Rl(u16 x, u16 y, u16 z, f32 min, f32 max, u32 bit_count);
Vec4 DecompressVec4Rl(u16 x, u16 y, u16 z, u16 w, u32 bit_count);
Vec4 DecompressVec4Rl(
    u16 x, u16 y, u16 z, u16 w, f32 min, f32 max, u32 bit_count);
}  // namespace math
}  // namespace comet

#endif  // COMET_CORE_MATH_COMPRESSION_H_
