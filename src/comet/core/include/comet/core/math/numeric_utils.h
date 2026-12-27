// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_MATH_NUMERIC_UTILS_H_
#define COMET_CORE_MATH_NUMERIC_UTILS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <bit>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/math/math_scalar.h"

namespace comet {
namespace math {
template <typename T>
constexpr T kEpsilonV{static_cast<T>(1e-6)};

constexpr f32 kEpsilonF32{kEpsilonV<f32>};
constexpr f64 kEpsilonF64{kEpsilonV<f64>};
constexpr f32 kNormalizeSquaredEpsilon{1e-8f};

// Construct 2^exponent exactly in the requested IEEE 754 format.
// Outside its representable range, return positive zero or positive infinity.
template <typename T>
  requires(is_same_v<T, f32> || is_same_v<T, f64>)
[[nodiscard]] constexpr T PowerOfTwo(s32 exponent) noexcept {
  using Layout = conditional_t<is_same_v<T, f32>, Binary32, Binary64>;
  using UInt = Layout::Storage;

  // Case: underflow or overflow. Check before doing any exponent arithmetic.
  if (exponent < Layout::kMinSubnormalExponent) return T{0};
  if (exponent > Layout::kMaxNormalExponent) {
    return std::bit_cast<T>(Layout::kInfinity);
  }

  // Case: subnormal. The encoded exponent field remains zero.
  //
  // Binary32 examples:
  //   s eeeeeeee fffffffffffffffffffffff
  //   0 00000000 00000000000000000000001 = 2^-149
  //   0 00000000 00000000000000000000010 = 2^-148
  //   0 00000000 00000000000000000000100 = 2^-147
  //   0 00000000 00000000000000000001000 = 2^-146
  //
  // Starting from the smallest positive subnormal (bit 0),
  // each left shift doubles the represented value.
  //
  // The difference between the requested exponent and the
  // smallest subnormal exponent gives the number of shifts.
  //
  // Example: 2^-145 requires -145 - (-149) = 4 shifts.
  if (exponent < Layout::kMinNormalExponent) {
    const auto shift{exponent - Layout::kMinSubnormalExponent};
    return std::bit_cast<T>(UInt{1} << shift);
  }

  // Case: normal. The implicit 1 supplies the entire significand, so only the
  // biased exponent field needs to be set.
  const auto biased{
      static_cast<UInt>(exponent + static_cast<s32>(Layout::kBias))};
  return std::bit_cast<T>(biased << Layout::kFractionBits);
}

// Return zero if the next multiple cannot be represented.
[[nodiscard]] constexpr usize RoundUpToMultiple(
    usize value, usize multiple) noexcept {
  COMET_ASSERT(
      multiple > 0, "math::RoundUpToMultiple",
      "multiple must be greater than zero", "multiple", multiple);

  // Adding multiple - 1 up front can overflow even when the result fits.
  const auto remainder{value % multiple};
  if (remainder == 0) return value;

  const auto padding{multiple - remainder};
  return value > kUSizeMax - padding ? 0 : value + padding;
}

[[nodiscard]] constexpr usize RoundDownToMultiple(
    usize value, usize multiple) noexcept {
  COMET_ASSERT(
      multiple > 0, "math::RoundDownToMultiple",
      "multiple must be greater than zero", "multiple", multiple);

  return value - (value % multiple);
}

[[nodiscard]] constexpr usize RoundDownToMultiplePow2(
    usize value, usize multiple) noexcept {
  COMET_ASSERT(
      multiple > 0, "math::RoundDownToMultiplePow2",
      "multiple must be greater than zero", "multiple", multiple);
  COMET_ASSERT(
      (multiple & (multiple - 1)) == 0, "math::RoundDownToMultiplePow2",
      "multiple is not a power of 2", "multiple", multiple);

  // For a power of two, multiple - 1 masks off just the remainder bits.
  return value & ~(multiple - 1);
}

// Divide an unsigned integer by 2^shift, rounding to the nearest integer.
// Halfway values are rounded upward.
//
// Examples:
//   * RoundShiftRight(13u, 2) == 3  (3.25 -> 3)
//   * RoundShiftRight(14u, 2) == 4  (3.50 -> 4)
//   * RoundShiftRight(15u, 2) == 4  (3.75 -> 4)
template <typename T>
  requires(is_integral_v<T> && !is_signed_v<T> && !is_same_v<T, bool>)
[[nodiscard]] constexpr T RoundShiftRight(T value, u32 shift) noexcept {
  constexpr u32 kWidth{sizeof(T) * kCharBit};

  // Case: no bits are discarded (value is unchanged).
  if (shift == 0) return value;

  // Case: more bits are discarded than the type contains.
  if (shift > kWidth) return 0;

  // Extract the most significant discarded bit.
  //
  // When dividing by 2^shift, the discarded bits form the remainder.
  // The highest discarded bit has a weight of 2^(shift - 1), which is exactly
  // half the divisor.
  //
  // If this bit is set, the remainder is at least half the divisor, so we round
  // up. Otherwise, even if all lower bits are set, the remainder is strictly
  // below half the divisor.
  //
  // Example: dividing by 8 (shift == 3).
  //   * 011 = 3 -> below half -> round down.
  //   * 100 = 4 -> exactly half -> round up.
  //   * 101 = 5 -> above half -> round up.
  const auto increment{(value >> (shift - 1)) & T{1}};

  // Case: all bits are discarded.
  if (shift == kWidth) return static_cast<T>(increment);

  // Case: only some bits are discarded.
  // Truncate the value first, then apply the rounding increment.
  // Adding before shifting could overflow when the original value is close to
  // the maximum representable unsigned integer.
  return static_cast<T>((value >> shift) + increment);
}

template <typename T>
[[nodiscard]] constexpr bool IsAtLeastWithinTolerance(
    T value, T target, T eps = kEpsilonV<T>) noexcept {
  return value >= target - eps;
}

template <typename T>
[[nodiscard]] constexpr bool IsAtMostWithinTolerance(
    T value, T target, T eps = kEpsilonV<T>) noexcept {
  return value <= target + eps;
}

template <typename T>
[[nodiscard]] constexpr bool IsAlmostZero(T v, T eps = kEpsilonV<T>) noexcept {
  return Abs(v) <= eps;
}

template <typename T>
[[nodiscard]] constexpr bool AreNearlyEqual(
    T a, T b, T eps = kEpsilonV<T>) noexcept {
  return Abs(a - b) <= eps;
}

template <typename T>
[[nodiscard]] constexpr T AvoidZero(T v, T eps = kEpsilonV<T>) noexcept {
  return IsAlmostZero(v, eps) ? (v < T{0} ? -eps : eps) : v;
}
}  // namespace math
}  // namespace comet

#endif  // COMET_CORE_MATH_NUMERIC_UTILS_H_
