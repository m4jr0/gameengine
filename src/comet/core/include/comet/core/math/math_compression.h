// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_MATH_COMPRESSION_H_
#define COMET_CORE_MATH_COMPRESSION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <bit>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/math/numeric_utils.h"
#include "comet/core/math/vector.h"

namespace comet {
namespace math {
namespace internal {
namespace half {
static_assert(Binary32::kSignBit > Binary16::kSignBit);
static_assert(Binary32::kFractionBits > Binary16::kFractionBits);
static_assert(Binary32::kBias > Binary16::kBias);
inline constexpr u32 kSignShift{Binary32::kSignBit - Binary16::kSignBit};
inline constexpr u32 kDiscardedBits{
    Binary32::kFractionBits - Binary16::kFractionBits};
inline constexpr u32 kBiasDelta{Binary32::kBias - Binary16::kBias};
static_assert(kBiasDelta > Binary16::kFractionBits);
inline constexpr u32 kMinRoundingExponent{kBiasDelta - Binary16::kFractionBits};

// A subnormal has no implicit leading bit. Its least significant bit
// represents 2^(1 - bias - fraction bits), or 2^-24 for binary16.
inline constexpr f32 kSubnormalStep{0x1p-24f};
}  // namespace half
}  // namespace internal

// Round the magnitude first, then restore the sign. This preserves the
// cooked pose format's rule that exact ties round away from zero.
[[nodiscard]] constexpr u16 PackHalf(f32 value) noexcept {
  using namespace internal::half;
  const auto bits{std::bit_cast<u32>(value)};
  const auto sign{(bits & Binary32::kSignMask) >> kSignShift};
  const auto exponent{
      (bits >> Binary32::kFractionBits) & Binary32::kExponentMask};
  const auto fraction{bits & Binary32::kFractionMask};

  // Case: NaN. Keep the high payload bits. If every set bit was discarded,
  // force the low bit to 1 because an all-zero payload would mean infinity.
  if (exponent == Binary32::kExponentMask && fraction != 0) {
    const auto payload{fraction >> kDiscardedBits};
    return static_cast<u16>(
        sign | Binary16::kInfinity | (payload == 0 ? 1u : payload));
  }

  // Case: infinity or an exponent too large for any finite half.
  if (exponent >= kBiasDelta + Binary16::kExponentMask) {
    return static_cast<u16>(sign | Binary16::kInfinity);
  }

  // Case: signed zero or a magnitude below half a subnormal step (2^-25).
  if (exponent < kMinRoundingExponent) return static_cast<u16>(sign);

  // Case: subnormal range. Restore the leading 1 before aligning to 2^-24.
  // Rounding at the upper boundary can produce the smallest normal half.
  if (exponent <= kBiasDelta) {
    const auto shift{kDiscardedBits + 1 + kBiasDelta - exponent};
    const auto rounded{
        RoundShiftRight(Binary32::kImplicitBit | fraction, shift)};
    return static_cast<u16>(sign | rounded);
  }

  // Case: normal range. Add the rounded fraction so a carry can advance
  // the exponent, including the final step from a finite value to infinity.
  const auto magnitude{(exponent - kBiasDelta) << Binary16::kFractionBits};
  return static_cast<u16>(
      sign | (magnitude + RoundShiftRight(fraction, kDiscardedBits)));
}

[[nodiscard]] constexpr f32 UnpackHalf(u16 value) noexcept {
  using namespace internal::half;
  const auto sign{static_cast<u32>(value & Binary16::kSignMask) << kSignShift};
  const auto exponent{
      (static_cast<u32>(value) >> Binary16::kFractionBits) &
      Binary16::kExponentMask};
  const auto fraction{static_cast<u32>(value & Binary16::kFractionMask)};

  // Case: signed zero or subnormal. Each step is exact in binary32.
  if (exponent == 0) {
    const auto magnitude{static_cast<f32>(fraction) * kSubnormalStep};
    return sign != 0 ? -magnitude : magnitude;
  }

  // Case: infinities and NaNs keep an all-ones exponent and their payload.
  // Case: normal values retain their exponent after adjusting the bias.
  const auto biased{
      exponent == Binary16::kExponentMask ? Binary32::kExponentMask
                                          : exponent + kBiasDelta};
  return std::bit_cast<f32>(
      sign |
      (biased << Binary32::kFractionBits) |
      (fraction << kDiscardedBits));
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
