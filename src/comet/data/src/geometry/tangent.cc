// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/geometry/tangent.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/math_scalar.h"
#include "comet/core/math/numeric_utils.h"

namespace comet {
namespace geometry {
namespace internal {
math::Vec3 GetFallbackTangentAxis(const math::Vec3& normal) {
  return math::Abs(normal.y) < .999f ? math::Vec3{.0f, 1.0f, .0f}
                                     : math::Vec3{1.0f, .0f, .0f};
}

math::Vec3 SanitizeNormal(math::Vec3 normal) {
  if (!math::IsAlmostZero(math::GetSquaredMagnitude(normal))) {
    math::Normalize(normal);
    return normal;
  }

  return math::Vec3{.0f, 1.0f, .0f};
}
}  // namespace internal

math::Vec4 GenerateTangentWithSign(const math::Vec3& raw_normal,
                                   const math::Vec3& raw_tangent,
                                   const math::Vec3* raw_bitangent) {
  const auto normal{internal::SanitizeNormal(raw_normal)};
  auto tangent{raw_tangent};

  if (math::IsAlmostZero(math::GetSquaredMagnitude(tangent))) {
    tangent = math::Cross(internal::GetFallbackTangentAxis(normal), normal);
  }

  tangent = tangent - normal * math::Dot(normal, tangent);

  if (math::IsAlmostZero(math::GetSquaredMagnitude(tangent))) {
    tangent = math::Cross(internal::GetFallbackTangentAxis(normal), normal);
  }

  math::Normalize(tangent);
  auto sign{1.0f};

  if (raw_bitangent != nullptr) {
    auto bitangent{*raw_bitangent};

    if (!math::IsAlmostZero(math::GetSquaredMagnitude(bitangent))) {
      math::Normalize(bitangent);
      sign = math::Dot(math::Cross(normal, tangent), bitangent) < .0f ? -1.0f
                                                                      : 1.0f;
    }
  }

  return math::Vec4{tangent.x, tangent.y, tangent.z, sign};
}
}  // namespace geometry
}  // namespace comet
