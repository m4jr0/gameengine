// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_GEOMETRY_TANGENT_H_
#define COMET_DATA_GEOMETRY_TANGENT_H_

#include "comet/core/essentials.h"
#include "comet/core/math/vector.h"

namespace comet {
namespace geometry {
math::Vec4 GenerateTangentWithSign(const math::Vec3& raw_normal,
                                   const math::Vec3& raw_tangent,
                                   const math::Vec3* raw_bitangent = nullptr);
}  // namespace geometry
}  // namespace comet

#endif  // COMET_DATA_GEOMETRY_TANGENT_H_
