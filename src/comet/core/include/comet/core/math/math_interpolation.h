// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_MATH_INTERPOLATION_H_
#define COMET_CORE_MATH_INTERPOLATION_H_

#include "comet/core/essentials.h"
#include "comet/core/math/geometry.h"
#include "comet/core/math/math_scalar.h"
#include "comet/core/math/quaternion.h"

namespace comet {
namespace math {
template <typename T1, typename T2>
inline T1 Lerp(T1 a, T1 b, T2 t) {
  return a + (b - a) * t;
}

// https://gitlab.com/bztsrc/slerp-opt
template <typename T>
Quat Slerp(const Quat& quat_a, const Quat& quat_b, T t) {
#ifdef COMET_USE_LERP_FOR_SLERP
  const auto d{quat_a.x * quat_b.x + quat_a.y * quat_b.y + quat_a.z * quat_b.z +
               quat_a.w * quat_b.w};
  auto result{Lerp(quat_a, d < 0 ? -quat_b : quat_b, t)};
  Normalize(result);
  return result;
#else
  auto a{1.0 - t};
  auto b{t};
  const auto d{quat_a.x * quat_b.x + quat_a.y * quat_b.y + quat_a.z * quat_b.z +
               quat_a.w * quat_b.w};
  auto c{Abs(d)};
  const auto use_lerp{c >= .999};

  if (!use_lerp) {
    c = Acos(c);
    b = 1 / Sin(c);
    a = Sin(a * c) * b;
    b *= Sin(t * c);
  }

  // The near-identical fallback must also take the shortest path (q and -q
  // represent the same rotation).
  if (d < 0) {
    b = -b;
  }

  Quat result{static_cast<f32>(quat_a.w * a + quat_b.w * b),
              static_cast<f32>(quat_a.x * a + quat_b.x * b),
              static_cast<f32>(quat_a.y * a + quat_b.y * b),
              static_cast<f32>(quat_a.z * a + quat_b.z * b)};
  if (use_lerp) Normalize(result);
  return result;
#endif  // COMET_USE_LERP_FOR_SLERP
}
}  // namespace math
}  // namespace comet

#endif  // COMET_CORE_MATH_INTERPOLATION_H_
