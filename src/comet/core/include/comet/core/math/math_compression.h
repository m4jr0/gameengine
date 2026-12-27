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

// Each binary16 subnormal is an integer multiple of 2^-24. This step is
// exactly representable as a normal binary32 value.
inline constexpr f32 kSubnormalStep{
    PowerOfTwo<f32>(Binary16::kSubnormalExponent)};
}  // namespace half
}  // namespace internal

// Convert an IEEE 754 binary32 value to binary16.
//
// Binary32: s eeeeeeee fffffffffffffffffffffff
// Binary16: s eeeee    ffffffffff
//
// Round the magnitude first, then restore the sign.
[[nodiscard]] constexpr u16 PackHalf(f32 value) noexcept {
  using namespace internal::half;

  const auto bits{std::bit_cast<u32>(value)};
  const auto sign{(bits & Binary32::kSignMask) >> kSignShift};
  const auto exponent{
      (bits >> Binary32::kFractionBits) & Binary32::kExponentMask};
  const auto fraction{bits & Binary32::kFractionMask};

  // Case: NaN.
  //
  // Binary32: s 11111111 ppppppppppppppppppppppp
  // Binary16: s 11111    pppppppppp
  //
  // Both formats represent NaN with an all-ones exponent and a nonzero fraction
  // (payload).
  //
  // Preserve the highest payload bits. If every set bit is discarded, force the
  // lowest bit to 1 to prevent the result from becoming infinity.
  if (exponent == Binary32::kExponentMask && fraction != 0) {
    const auto payload{fraction >> kDiscardedBits};
    return static_cast<u16>(
        sign | Binary16::kInfinity | (payload == 0 ? 1u : payload));
  }

  // Case: infinity or an exponent too large for any finite half.
  //
  // Binary16 reserves its all-ones exponent (11111, or 31) for infinity and
  // NaN. Its largest finite unbiased exponent is therefore 30 - 15 = 15.
  //
  // This means that exponent - 112 must be strictly below 31 to represent a
  // finite magnitude, as far as the upper exponent limit is concerned.
  //
  // Therefore, exponent - kBiasDelta >= Binary16::kExponentMask is treated as
  // infinity (NaN has already been handled).
  //
  // Rearranging the condition as exponent >= kBiasDelta +
  // Binary16::kExponentMask avoids unsigned underflow when exponent is smaller
  // than kBiasDelta.
  if (exponent >= kBiasDelta + Binary16::kExponentMask) {
    return static_cast<u16>(sign | Binary16::kInfinity);
  }

  // Case: signed zero or a magnitude too small to survive rounding.
  //
  // Binary32 zero: s 00000000 00000000000000000000000
  // Binary32 tiny: s eeeeeeee fffffffffffffffffffffff
  // Binary16:      s 00000    0000000000
  //
  // The smallest positive binary16 subnormal is 2^-24.
  // Magnitudes strictly below half that value (2^-25) round to zero.
  // Preserve the sign even when the magnitude disappears.
  if (exponent < kMinRoundingExponent) return static_cast<u16>(sign);

  // Case: subnormal range.
  //
  // Binary32: s eeeeeeee fffffffffffffffffffffff
  // Binary16: s 00000    ffffffffff
  //
  // A normal binary32 significand has an implicit leading 1,
  // whereas a subnormal binary16 significand has an implicit 0.
  //
  // Restore the leading 1 explicitly before shifting the significand
  // to align it with the binary16 subnormal step (2^-24).
  //
  // Example: 2^-24.
  // Binary32: s 01100111 00000000000000000000000
  // Binary16: s 00000    0000000001
  //
  // Rounding can carry into the exponent field at the upper
  // boundary, producing the smallest normal binary16 value:
  //           s 00001    0000000000
  if (exponent <= kBiasDelta) {
    const auto shift{kDiscardedBits + 1 + kBiasDelta - exponent};
    const auto rounded{
        RoundShiftRight(Binary32::kImplicitBit | fraction, shift)};
    return static_cast<u16>(sign | rounded);
  }

  // Case: normal range.
  //
  // Binary32: s eeeeeeee fffffffffffffffffffffff
  // Binary16: s eeeee    ffffffffff
  //
  // Convert the exponent from bias 127 to bias 15 and round the
  // fraction from 23 bits to 10 bits.
  //
  // Use addition instead of bitwise OR so that a rounding carry
  // can propagate from the fraction into the exponent.
  //
  // Example of a rounding carry:
  // Before: s 01111 1111111111
  // After:  s 10000 0000000000
  //
  // At the upper representable boundary, this carry can also
  // produce infinity:
  // Before: s 11110 1111111111
  // After:  s 11111 0000000000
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
