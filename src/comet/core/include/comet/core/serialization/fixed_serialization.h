// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_FIXED_SERIALIZATION_H_
#define COMET_CORE_SERIALIZATION_FIXED_SERIALIZATION_H_

#include "comet/core/container/array.h"
#include "comet/core/container/map.h"
#include "comet/core/serialization/serialization.h"

namespace comet {
namespace serialization {
template <typename T, usize N>
struct SerializationTraits<StaticArray<T, N>> {
  template <typename A>
  static bool Write(A& archive, const StaticArray<T, N>& value) {
    for (usize i{0}; i < N; ++i) {
      if (!Serialize(archive, value[i])) return false;
    }
    return true;
  }

  static bool Read(BinaryReader& archive, StaticArray<T, N>& value) {
    for (usize i{0}; i < N; ++i) {
      if (!Deserialize(archive, value[i])) return false;
    }
    return true;
  }
};

template <typename K, typename V>
struct SerializationTraits<Pair<K, V>> {
  template <typename A>
  static bool Write(A& archive, const Pair<K, V>& value) {
    return Serialize(archive, value.key) && Serialize(archive, value.value);
  }

  static bool Read(BinaryReader& archive, Pair<K, V>& value) {
    return Deserialize(archive, value.key) &&
           Deserialize(archive, value.value);
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_CORE_SERIALIZATION_FIXED_SERIALIZATION_H_
