// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <cmath>
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/geometry.h"
#include "comet/core/math/math_interpolation.h"

namespace {
using namespace comet;

void CheckVector(const math::Vec3& actual, const math::Vec3& expected) {
  for (s32 i{0}; i < math::GetComponentCount(actual); ++i) {
    CHECK(std::abs(actual[i] - expected[i]) < .0001f);
  }
}
}  // namespace

TEST_CASE("Tolerance bounds admit rounding on the correct side",
          "[comet][math][tolerance]") {
  using namespace comet::math;
  CHECK(IsAtLeastWithinTolerance(.875f, 1.0f, .125f));
  CHECK_FALSE(IsAtLeastWithinTolerance(.75f, 1.0f, .125f));
  CHECK(IsAtLeastWithinTolerance(2.0f, 1.0f, .125f));
  CHECK(IsAtMostWithinTolerance(1.125f, 1.0f, .125f));
  CHECK_FALSE(IsAtMostWithinTolerance(1.25f, 1.0f, .125f));
  CHECK(IsAtMostWithinTolerance(.5f, 1.0f, .125f));
  CHECK_FALSE(AreNearlyEqual(2.0f, 1.0f, .125f));
  CHECK_FALSE(AreNearlyEqual(.5f, 1.0f, .125f));
}

TEST_CASE("Matrix to quaternion preserves rotation in every trace branch",
          "[comet][math][rotation]") {
  using namespace comet;
  // Independently constructed rotations, with nonzero sine in each branch.
  const f32 angles[]{60.0f, 150.0f, -150.0f, 180.0f};
  for (const auto angle : angles) {
    const auto radians{math::ConvertToRadians(angle)};
    const auto c{std::cos(radians)};
    const auto s{std::sin(radians)};
    const math::Mat3 matrices[]{
        {1, 0, 0, 0, c, s, 0, -s, c},
        {c, 0, -s, 0, 1, 0, s, 0, c},
        {c, s, 0, -s, c, 0, 0, 0, 1}};
    for (const auto& matrix : matrices) {
      const auto q{math::ToQuaternion(matrix)};
      for (s32 i{0}; i < math::GetColumnCount(matrix); ++i) {
        math::Vec3 axis{.0f};
        axis[i] = 1.0f;
        CheckVector(q * axis, matrix[i]);
      }

      const math::Vec3 position{3.0f, -2.0f, 4.0f};
      const math::Vec3 scale{2.0f, 3.0f, 4.0f};
      const auto transform{math::ToTranslateMatrix(position) *
                           math::Mat4{matrix} * math::ToScaleMatrix(scale)};
      math::Vec3 extracted_position{}, extracted_scale{};
      math::Quat extracted_rotation{};
      math::DecomposeTransform(transform, extracted_position,
                               extracted_rotation, extracted_scale);
      CheckVector(extracted_position, position);
      CheckVector(extracted_scale, scale);
      for (s32 i{0}; i < math::GetColumnCount(matrix); ++i) {
        math::Vec3 axis{.0f};
        axis[i] = 1.0f;
        CheckVector(extracted_rotation * axis, matrix[i]);
      }
    }
  }
}

TEST_CASE("Quaternion interpolation takes the shortest path even for antipodes",
          "[comet][math][rotation]") {
  using namespace comet;
  const math::Quat q{.5f, .5f, .5f, .5f};
  const math::Vec3 axis{1.0f, .0f, .0f};
  const math::Vec3 expected{.0f, 1.0f, .0f};
  CheckVector(math::Slerp(q, -q, .5f) * axis, expected);
  CheckVector(math::Slerp(-q, q, .25f) * axis, expected);
}

TEST_CASE("Nlerp uses the shortest arc and produces a unit quaternion",
          "[comet][math][rotation]") {
  using namespace comet;
  const math::Quat a{1.f, 0.f, 0.f, 0.f};
  const math::Quat b{.5f, 0.f, 0.f, std::sqrt(.75f)};
  const auto q{math::Nlerp(a, -b, .5f)};
  CHECK(std::abs(math::Dot(q, q) - 1.f) < .00001f);
  CheckVector(q * math::Vec3{1.f, 0.f, 0.f}, {.5f, std::sqrt(.75f), 0.f});
}
