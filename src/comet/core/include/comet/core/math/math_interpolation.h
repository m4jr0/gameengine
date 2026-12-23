// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_MATH_INTERPOLATION_H_
#define COMET_CORE_MATH_INTERPOLATION_H_

#include "comet/core/essentials.h"
#include "comet/core/math/geometry.h"
#include "comet/core/math/math_scalar.h"
#include "comet/core/math/numeric_utils.h"
#include "comet/core/math/quaternion.h"

namespace comet {
namespace math {
template <typename T1, typename T2>
inline T1 Lerp(T1 a, T1 b, T2 t) {
  return a + (b - a) * t;
}

namespace internal {
// The caller has already chosen the quaternion hemisphere.
inline Quat NlerpAligned(const Quat& a, const Quat& b, f32 t) {
  auto result{Lerp(a, b, t)};
  Normalize(result);
  return result;
}
}  // namespace internal

inline Quat Nlerp(const Quat& a, const Quat& b, f32 t) {
  return internal::NlerpAligned(a, Dot(a, b) < .0f ? -b : b, t);
}

template <typename T>
Quat Slerp(const Quat& quat_a, const Quat& quat_b, T t) {
#ifdef COMET_USE_LERP_FOR_SLERP
  return Nlerp(quat_a, quat_b, static_cast<f32>(t));
#else
  const auto d{Dot(quat_a, quat_b)};
  const auto end{d < .0f ? -quat_b : quat_b};
  const auto cosine{Abs(d)};

  constexpr f32 kLinearBlendTolerance{.001f};
  if (IsAtLeastWithinTolerance(cosine, 1.0f, kLinearBlendTolerance)) {
    return internal::NlerpAligned(quat_a, end, static_cast<f32>(t));
  }

  const auto angle{Acos(cosine)};
  const auto inv_sine{1.0f / Sin(angle)};
  const auto a{Sin((1.0f - static_cast<f32>(t)) * angle) * inv_sine};
  const auto b{Sin(static_cast<f32>(t) * angle) * inv_sine};

  return quat_a * a + end * b;
#endif
}
}  // namespace math
}  // namespace comet

#endif  // COMET_CORE_MATH_INTERPOLATION_H_
