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

// One-sided bounds allow a small error on the rejected side.
// Use AreNearlyEqual for a tolerance on both sides.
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
