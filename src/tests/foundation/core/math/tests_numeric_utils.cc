// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/core/math/numeric_utils.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cmath>
#include <limits>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

namespace comet {
namespace comettests {
namespace {
template <typename T>
void CheckPowersOfTwo() {
  using Limits = std::numeric_limits<T>;
  constexpr s32 kMin{Limits::min_exponent - Limits::digits};
  constexpr s32 kMax{Limits::max_exponent - 1};

  static_assert(math::PowerOfTwo<T>(kS32Min) == T{0});
  static_assert(math::PowerOfTwo<T>(kMin - 1) == T{0});
  static_assert(math::PowerOfTwo<T>(kMin) == Limits::denorm_min());
  static_assert(math::PowerOfTwo<T>(Limits::min_exponent - 1) == Limits::min());
  static_assert(math::PowerOfTwo<T>(0) == T{1});
  static_assert(math::PowerOfTwo<T>(kMax + 1) == Limits::infinity());
  static_assert(math::PowerOfTwo<T>(kS32Max) == Limits::infinity());

  // C++20 permits ldexp as a runtime reference for every representable power.
  for (s32 exponent{kMin}; exponent <= kMax; ++exponent) {
    if (math::PowerOfTwo<T>(exponent) != std::ldexp(T{1}, exponent)) {
      FAIL("Incorrect power of two at exponent " << exponent);
    }
  }
}

TEST_CASE("Powers of two span normal and subnormal values", "[comet][math]") {
  STATIC_REQUIRE(Binary16::kMinNormalExponent == -14);
  STATIC_REQUIRE(Binary16::kMaxNormalExponent == 15);
  STATIC_REQUIRE(Binary16::kMinSubnormalExponent == -24);
  STATIC_REQUIRE(
      math::PowerOfTwo<f32>(Binary16::kMinSubnormalExponent) == 0x1p-24f);
  CheckPowersOfTwo<f32>();
  CheckPowersOfTwo<f64>();
}

TEST_CASE("Rounding to multiples preserves exact values", "[comet][math]") {
  STATIC_REQUIRE(math::RoundUpToMultiple(0, 5) == 0);
  STATIC_REQUIRE(math::RoundUpToMultiple(10, 5) == 10);
  STATIC_REQUIRE(math::RoundUpToMultiple(11, 5) == 15);
  STATIC_REQUIRE(math::RoundDownToMultiple(10, 5) == 10);
  STATIC_REQUIRE(math::RoundDownToMultiple(14, 5) == 10);
  STATIC_REQUIRE(math::RoundDownToMultiple(4, 5) == 0);

  STATIC_REQUIRE(math::RoundUpToMultiple(kUSizeMax, kUSizeMax) == kUSizeMax);
  STATIC_REQUIRE(
      math::RoundUpToMultiple(kUSizeMax - 1, kUSizeMax) == kUSizeMax);
  STATIC_REQUIRE(math::RoundUpToMultiple(kUSizeMax, 2) == 0);

  for (usize value{0}; value <= 32; ++value) {
    CHECK(
        math::RoundDownToMultiplePow2(value, 8) ==
        math::RoundDownToMultiple(value, 8));
  }
}
}  // namespace
}  // namespace comettests
}  // namespace comet
