// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_MATH_NUMERIC_UTILS_H_
#define COMET_CORE_MATH_NUMERIC_UTILS_H_

#include "comet/core/essentials.h"
#include "comet/core/math/math_scalar.h"

namespace comet {
namespace math {
template <typename T>
constexpr T kEpsilonV{static_cast<T>(1e-6)};

constexpr f32 kEpsilonF32{kEpsilonV<f32>};
constexpr f64 kEpsilonF64{kEpsilonV<f64>};
constexpr f32 kNormalizeSquaredEpsilon{1e-8f};

// Divide by 2^shift, rounding to nearest with ties upward. The highest
// discarded bit decides whether to round up. Adding after the shift avoids
// overflow even at the largest unsigned value.
template <typename T>
  requires(is_integral_v<T> && !is_signed_v<T> && !is_same_v<T, bool>)
[[nodiscard]] constexpr T RoundShiftRight(T value, u32 shift) noexcept {
  constexpr u32 kWidth{sizeof(T) * kCharBit};
  if (shift == 0) return value;
  if (shift > kWidth) return 0;

  const auto increment{(value >> (shift - 1)) & T{1}};
  if (shift == kWidth) return static_cast<T>(increment);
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
