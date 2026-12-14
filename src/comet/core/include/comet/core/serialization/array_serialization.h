// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_ARRAY_SERIALIZATION_H_
#define COMET_CORE_SERIALIZATION_ARRAY_SERIALIZATION_H_

#include <utility>

#include "comet/core/container/array.h"
#include "comet/core/serialization/serialization.h"

namespace comet {
namespace serialization {
template <typename T>
struct SerializationTraits<Array<T>> {
  template <typename A>
  static bool Write(A& archive, const Array<T>& value) {
    if (!Serialize(archive, static_cast<u64>(value.GetSize()))) return false;
    for (usize i{0}; i < value.GetSize(); ++i) {
      if (!Serialize(archive, value[i])) return false;
    }
    return true;
  }

  static bool Read(BinaryReader& archive, Array<T>& value) {
    u64 encoded{};
    if (!Deserialize(archive, encoded)) return false;
    if (encoded > std::numeric_limits<usize>::max() / sizeof(T)) {
      return archive.Fail(ArchiveError::Overflow);
    }

    const auto count{static_cast<usize>(encoded)};
    auto* allocator{archive.GetAllocator()};
    if (count != 0 && allocator == nullptr) {
      return archive.Fail(ArchiveError::MissingAllocator);
    }

    // Reject truncated scalar arrays before allocating.
    if constexpr (Scalar<T>) {
      if (count > archive.GetRemainingSize() / sizeof(T)) {
        return archive.Fail(ArchiveError::OutOfBounds);
      }
    }

    if (!archive.ClaimCollection(count, sizeof(T))) return false;

    auto decoded{Array<T>::WithCapacity(allocator, count)};
    for (usize i{0}; i < count; ++i) {
      auto& element{decoded.EmplaceLast()};
      if (!Deserialize(archive, element)) return false;
    }

    value = std::move(decoded);
    return true;
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_CORE_SERIALIZATION_ARRAY_SERIALIZATION_H_
