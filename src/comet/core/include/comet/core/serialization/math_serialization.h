// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_MATH_SERIALIZATION_H_
#define COMET_CORE_SERIALIZATION_MATH_SERIALIZATION_H_

#include "comet/core/math/matrix.h"
#include "comet/core/math/quaternion.h"
#include "comet/core/math/vector.h"
#include "comet/core/serialization/serialization.h"

namespace comet {
namespace serialization {
// A matrix serializes its columns, each vector its scalar components.
template <typename T>
  requires(requires(const T& v) { math::GetComponentCount(v); } ||
           requires(const T& m) { math::GetColumnCount(m); })
struct SerializationTraits<T> {
  static constexpr s32 GetCount(const T& value) {
    if constexpr (requires { math::GetColumnCount(value); }) {
      return math::GetColumnCount(value);
    } else {
      return math::GetComponentCount(value);
    }
  }

  template <typename A>
  static bool Write(A& archive, const T& value) {
    for (s32 i{0}; i < GetCount(value); ++i) {
      if (!Serialize(archive, value[i])) return false;
    }

    return true;
  }

  static bool Read(BinaryReader& archive, T& value) {
    T decoded{};
    for (s32 i{0}; i < GetCount(decoded); ++i) {
      if (!Deserialize(archive, decoded[i])) return false;
    }

    value = decoded;
    return true;
  }
};

template <>
struct SerializationTraits<math::Quat> {
  template <typename A>
  static bool Write(A& archive, const math::Quat& value) {
    // Encode semantic components independently of native storage order.
    return Serialize(archive, value.x) && Serialize(archive, value.y) &&
           Serialize(archive, value.z) && Serialize(archive, value.w);
  }

  static bool Read(BinaryReader& archive, math::Quat& value) {
    math::Quat decoded{};

    if (!Deserialize(archive, decoded.x) || !Deserialize(archive, decoded.y) ||
        !Deserialize(archive, decoded.z) || !Deserialize(archive, decoded.w)) {
      return false;
    }

    value = decoded;
    return true;
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_CORE_SERIALIZATION_MATH_SERIALIZATION_H_
