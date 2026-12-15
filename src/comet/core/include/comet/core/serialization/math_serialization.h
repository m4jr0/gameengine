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
template <glm::length_t L, typename T, glm::qualifier Q>
struct SerializationTraits<glm::vec<L, T, Q>> {
  template <typename A>
  static bool Write(A& archive, const glm::vec<L, T, Q>& value) {
    for (glm::length_t i{0}; i < L; ++i) {
      if (!Serialize(archive, value[i])) return false;
    }

    return true;
  }

  static bool Read(BinaryReader& archive, glm::vec<L, T, Q>& value) {
    glm::vec<L, T, Q> decoded{};

    for (glm::length_t i{0}; i < L; ++i) {
      if (!Deserialize(archive, decoded[i])) return false;
    }

    value = decoded;
    return true;
  }
};

template <glm::length_t C, glm::length_t R, typename T, glm::qualifier Q>
struct SerializationTraits<glm::mat<C, R, T, Q>> {
  template <typename A>
  static bool Write(A& archive, const glm::mat<C, R, T, Q>& value) {
    for (glm::length_t i{0}; i < C; ++i) {
      if (!Serialize(archive, value[i])) return false;
    }

    return true;
  }

  static bool Read(BinaryReader& archive, glm::mat<C, R, T, Q>& value) {
    glm::mat<C, R, T, Q> decoded{};

    for (glm::length_t i{0}; i < C; ++i) {
      if (!Deserialize(archive, decoded[i])) return false;
    }

    value = decoded;
    return true;
  }
};

template <typename T, glm::qualifier Q>
struct SerializationTraits<glm::qua<T, Q>> {
  template <typename A>
  static bool Write(A& archive, const glm::qua<T, Q>& value) {
    // Encode semantic components independently of GLM storage order.
    return Serialize(archive, value.x) && Serialize(archive, value.y) &&
           Serialize(archive, value.z) && Serialize(archive, value.w);
  }

  static bool Read(BinaryReader& archive, glm::qua<T, Q>& value) {
    glm::qua<T, Q> decoded{};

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
