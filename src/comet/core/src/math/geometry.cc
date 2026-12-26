// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_core_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/core/math/geometry.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/math_scalar.h"
#include "comet/core/math/numeric_utils.h"

namespace comet {
namespace math {
Mat4 Rotate(const Mat4& model, f32 angle, const Vec3& axis) {
  const auto cos_angle{Cos(angle)};
  const auto sin_angle{Sin(angle)};

  const auto tmp_cos_x{axis.x * (1 - cos_angle)};
  const auto tmp_cos_y{axis.y * (1 - cos_angle)};
  const auto tmp_cos_z{axis.z * (1 - cos_angle)};

  const auto tmp_sin_x{axis.x * sin_angle};
  const auto tmp_sin_y{axis.y * sin_angle};
  const auto tmp_sin_z{axis.z * sin_angle};

  // Compute rotation matrix from axis and angle.
  Mat4 rotation{.0f};
  rotation[0][0] = cos_angle + axis.x * tmp_cos_x;
  rotation[0][1] = axis.y * tmp_cos_x + tmp_sin_z;
  rotation[0][2] = axis.z * tmp_cos_x - tmp_sin_y;
  rotation[1][0] = axis.x * tmp_cos_y - tmp_sin_z;
  rotation[1][1] = cos_angle + axis.y * tmp_cos_y;
  rotation[1][2] = axis.z * tmp_cos_y + tmp_sin_x;
  rotation[2][0] = axis.x * tmp_cos_z + tmp_sin_y;
  rotation[2][1] = axis.y * tmp_cos_z - tmp_sin_x;
  rotation[2][2] = cos_angle + axis.z * tmp_cos_z;

  Mat4 result{.0f};
  result[0][0] = model[0][0] * rotation[0][0] +
                 model[1][0] * rotation[0][1] +
                 model[2][0] * rotation[0][2];
  result[0][1] = model[0][1] * rotation[0][0] +
                 model[1][1] * rotation[0][1] +
                 model[2][1] * rotation[0][2];
  result[0][2] = model[0][2] * rotation[0][0] +
                 model[1][2] * rotation[0][1] +
                 model[2][2] * rotation[0][2];

  result[1][0] = model[0][0] * rotation[1][0] +
                 model[1][0] * rotation[1][1] +
                 model[2][0] * rotation[1][2];
  result[1][1] = model[0][1] * rotation[1][0] +
                 model[1][1] * rotation[1][1] +
                 model[2][1] * rotation[1][2];
  result[1][2] = model[0][2] * rotation[1][0] +
                 model[1][2] * rotation[1][1] +
                 model[2][2] * rotation[1][2];

  result[2][0] = model[0][0] * rotation[2][0] +
                 model[1][0] * rotation[2][1] +
                 model[2][0] * rotation[2][2];
  result[2][1] = model[0][1] * rotation[2][0] +
                 model[1][1] * rotation[2][1] +
                 model[2][1] * rotation[2][2];
  result[2][2] = model[0][2] * rotation[2][0] +
                 model[1][2] * rotation[2][1] +
                 model[2][2] * rotation[2][2];

  result[3][0] = model[3][0];
  result[3][1] = model[3][1];
  result[3][2] = model[3][2];
  result[3][3] = model[3][3];

  return result;
}

// https://en.wikipedia.org/wiki/Quaternions_and_spatial_rotation#Quaternion-derived_rotation_matrix
Mat4 ToRotationMatrix(const Quat& rotation) {
  Mat4 result{1.0f};

  const auto x{rotation.x};
  const auto y{rotation.y};
  const auto z{rotation.z};
  const auto w{rotation.w};

  const auto xx{x * x};
  const auto yy{y * y};
  const auto zz{z * z};
  const auto xy{x * y};
  const auto xz{x * z};
  const auto yz{y * z};
  const auto wx{w * x};
  const auto wy{w * y};
  const auto wz{w * z};

  result[0][0] = 1.0f - 2.0f * (yy + zz);
  result[0][1] = 2.0f * (xy + wz);
  result[0][2] = 2.0f * (xz - wy);

  result[1][0] = 2.0f * (xy - wz);
  result[1][1] = 1.0f - 2.0f * (xx + zz);
  result[1][2] = 2.0f * (yz + wx);

  result[2][0] = 2.0f * (xz + wy);
  result[2][1] = 2.0f * (yz - wx);
  result[2][2] = 1.0f - 2.0f * (xx + yy);

  return result;
}

Mat4 Translate(const Mat4& model, const Vec3& translation) {
  const auto translation_mat{ToTranslateMatrix(translation)};
  return model * translation_mat;
}

Mat4 ToTranslateMatrix(const Vec3& translation) {
  Mat4 result{1.0f};
  result[3][0] = translation.x;
  result[3][1] = translation.y;
  result[3][2] = translation.z;
  return result;
}

Mat4 Scale(const Mat4& model, f32 scale_factor) {
  auto scale_mat{Mat4(1.0f)};
  scale_mat[0][0] = scale_factor;
  scale_mat[1][1] = scale_factor;
  scale_mat[2][2] = scale_factor;
  return model * scale_mat;
}

Mat4 Scale(const Mat4& model, const Vec3& scale_factors) {
  const auto scale_mat{ToScaleMatrix(scale_factors)};
  return model * scale_mat;
}

Mat4 ToScaleMatrix(const Vec3& scale) {
  Mat4 result{1.0f};
  result[0][0] = scale.x;
  result[1][1] = scale.y;
  result[2][2] = scale.z;
  return result;
}

Mat4 ToScaleMatrix(f32 scale_factor) {
  Mat4 result{1.0f};
  result[0][0] = scale_factor;
  result[1][1] = scale_factor;
  result[2][2] = scale_factor;
  return result;
}

Quat ToQuaternion(const glm::mat3& rotation_matrix) {
  // https://www.euclideanspace.com/maths/geometry/rotations/conversions/matrixToQuaternion/
  Quat quaternion{};

  const auto trace{
      rotation_matrix[0][0] + rotation_matrix[1][1] + rotation_matrix[2][2]};

  // Case: the scalar part (w) is the largest.
  if (trace > .0f) {
    const auto s{Sqrt(trace + 1.0f) * 2.0f};
    quaternion.w = .25f * s;
    quaternion.x = (rotation_matrix[1][2] - rotation_matrix[2][1]) / s;
    quaternion.y = (rotation_matrix[2][0] - rotation_matrix[0][2]) / s;
    quaternion.z = (rotation_matrix[0][1] - rotation_matrix[1][0]) / s;
  }

  // Other cases: either x, y or z is dominant.
  else if (
      rotation_matrix[0][0] > rotation_matrix[1][1] &&
      rotation_matrix[0][0] > rotation_matrix[2][2]) {
    const auto s{
        Sqrt(
            1.0f +
            rotation_matrix[0][0] -
            rotation_matrix[1][1] -
            rotation_matrix[2][2]) *
        2.0f};
    quaternion.w = (rotation_matrix[1][2] - rotation_matrix[2][1]) / s;
    quaternion.x = .25f * s;
    quaternion.y = (rotation_matrix[0][1] + rotation_matrix[1][0]) / s;
    quaternion.z = (rotation_matrix[0][2] + rotation_matrix[2][0]) / s;
  } else if (rotation_matrix[1][1] > rotation_matrix[2][2]) {
    const auto s{
        Sqrt(
            1.0f +
            rotation_matrix[1][1] -
            rotation_matrix[0][0] -
            rotation_matrix[2][2]) *
        2.0f};
    quaternion.w = (rotation_matrix[2][0] - rotation_matrix[0][2]) / s;
    quaternion.x = (rotation_matrix[0][1] + rotation_matrix[1][0]) / s;
    quaternion.y = .25f * s;
    quaternion.z = (rotation_matrix[1][2] + rotation_matrix[2][1]) / s;
  } else {
    const auto s{
        Sqrt(
            1.0f +
            rotation_matrix[2][2] -
            rotation_matrix[0][0] -
            rotation_matrix[1][1]) *
        2.0f};
    quaternion.w = (rotation_matrix[0][1] - rotation_matrix[1][0]) / s;
    quaternion.x = (rotation_matrix[0][2] + rotation_matrix[2][0]) / s;
    quaternion.y = (rotation_matrix[1][2] + rotation_matrix[2][1]) / s;
    quaternion.z = .25f * s;
  }

  return quaternion;
}

Vec3 ExtractTranslation(const Mat4& transform) {
  return Vec3{transform[3][0], transform[3][1], transform[3][2]};
}

bool IsFinite(const Mat4& transform) {
  for (glm::length_t col{0}; col < transform.length(); ++col) {
    for (glm::length_t row{0}; row < transform[col].length(); ++row) {
      if (!IsFinite(transform[col][row])) return false;
    }
  }

  return true;
}

bool HasValidForwardAxis(const Mat4& transform) {
  if (!IsFinite(transform)) return false;
  const auto length{GetMagnitude(Vec3{transform[2]})};
  return IsFinite(length) && length > kEpsilonF32;
}

bool HasProperRotationBasis(const Mat4& transform) {
  if (!IsFinite(transform)) return false;

  const auto scale{ExtractScale(transform)};
  if (!IsFinite(scale.x) || scale.x <= kEpsilonF32) return false;
  if (!IsFinite(scale.y) || scale.y <= kEpsilonF32) return false;
  if (!IsFinite(scale.z) || scale.z <= kEpsilonF32) return false;

  // Ignore scale, but reject shear and reflections.
  const auto x{Vec3{transform[0]} / scale.x};
  const auto y{Vec3{transform[1]} / scale.y};
  const auto z{Vec3{transform[2]} / scale.z};

  constexpr f32 kBasisTolerance{.001f};
  if (!IsAlmostZero(Dot(x, y), kBasisTolerance)) return false;
  if (!IsAlmostZero(Dot(x, z), kBasisTolerance)) return false;
  if (!IsAlmostZero(Dot(y, z), kBasisTolerance)) return false;

  return IsAtLeastWithinTolerance(Dot(Cross(x, y), z), 1.0f, kBasisTolerance);
}

Vec3 ExtractScale(const Mat4& transform) {
  Vec3 scale;

  scale.x =
      GetMagnitude(Vec3{transform[0][0], transform[0][1], transform[0][2]});
  scale.y =
      GetMagnitude(Vec3{transform[1][0], transform[1][1], transform[1][2]});
  scale.z =
      GetMagnitude(Vec3{transform[2][0], transform[2][1], transform[2][2]});

  return scale;
}

f32 ExtractUniformScale(const Mat4& transform) {
  const auto scale{ExtractScale(transform)};
  return AverageComponents(scale);
}

Mat3 ExtractRotationMatrix(const Mat4& transform) {
  Vec3 scale{};
  scale.x = GetMagnitude(Vec3(transform[0]));
  scale.y = GetMagnitude(Vec3(transform[1]));
  scale.z = GetMagnitude(Vec3(transform[2]));

  Mat3 rotation{};
  rotation[0] = Vec3(transform[0]) / (scale.x != .0f ? scale.x : 1.0f);
  rotation[1] = Vec3(transform[1]) / (scale.y != .0f ? scale.y : 1.0f);
  rotation[2] = Vec3(transform[2]) / (scale.z != .0f ? scale.z : 1.0f);

  return rotation;
}

Quat ExtractRotation(const Mat4& transform) {
  return ToQuaternion(ExtractRotationMatrix(transform));
}

Mat4 ComposeTransform(
    const Vec3& translation, const Quat& rotation, const Vec3& scale) {
  return ToTranslateMatrix(translation) *
         ToRotationMatrix(rotation) *
         ToScaleMatrix(scale);
}

Mat4 ComposeTransform(
    const Vec3& translation, const Quat& rotation, f32 scale) {
  return ToTranslateMatrix(translation) *
         ToRotationMatrix(rotation) *
         ToScaleMatrix(scale);
}

void DecomposeTransform(
    const Mat4& transform, Vec3& translation_out, Quat& rotation_out,
    Vec3& scale_out) {
  translation_out = ExtractTranslation(transform);
  scale_out = ExtractScale(transform);
  rotation_out = ExtractRotation(transform);
}

void DecomposeTransform(
    const Mat4& transform, Vec3& translation_out, Quat& rotation_out,
    f32& scale_out) {
  translation_out = ExtractTranslation(transform);
  scale_out = ExtractUniformScale(transform);
  rotation_out = ExtractRotation(transform);
}
}  // namespace math
}  // namespace comet
