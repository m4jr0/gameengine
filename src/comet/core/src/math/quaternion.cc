// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_core_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/core/math/quaternion.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/geometry.h"
#include "comet/core/math/vector.h"

namespace comet {
namespace math {
Quat& Normalize(Quat& quaternion) {
  Vec4 vector{quaternion.x, quaternion.y, quaternion.z, quaternion.w};
  Normalize(vector);
  quaternion = Quat{vector.w, vector.x, vector.y, vector.z};
  return quaternion;
}

Quat GetNormalizedCopy(const Quat& quaternion) {
  auto copy{quaternion};
  Normalize(copy);
  return copy;
}

Quat GetQuaternionRotation(f32 angle, const Vec3& axis) {
  const auto theta{angle / 2};
  const auto sin_theta{Sin(theta)};

  Quat quaternion{Cos(theta), axis.x * sin_theta, axis.y * sin_theta,
                  axis.z * sin_theta};
  return quaternion;
}
}  // namespace math
}  // namespace comet
