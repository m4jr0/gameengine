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
  STATIC_REQUIRE(Binary16::kSubnormalExponent == -24);
  STATIC_REQUIRE(
      math::PowerOfTwo<f32>(Binary16::kSubnormalExponent) == 0x1p-24f);
  CheckPowersOfTwo<f32>();
  CheckPowersOfTwo<f64>();
}
}  // namespace
}  // namespace comettests
}  // namespace comet
