// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_ARRAY_SERIALIZATION_H_
#define COMET_CORE_SERIALIZATION_ARRAY_SERIALIZATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/array.h"
#include "comet/core/serialization/serialization.h"
#include "comet/core/type_trait.h"

namespace comet {
namespace serialization {
// Only the elements count toward the array payload. Nested values retain
// their own prefixes. SizeArchive counts writes without storing the bytes.
template <typename Sequence>
[[nodiscard]] bool GetSerializedElementsSize(
    const Sequence& value, usize& size) {
  SizeArchive archive{};
  if (!SerializeElements(archive, value.GetData(), value.GetSize())) {
    return false;
  }

  size = archive.GetOffset();
  return true;
}

template <typename T>
struct SerializationTraits<Array<T>> {
  template <typename A>
  static bool Write(A& archive, const Array<T>& value) {
    if (!Serialize(archive, static_cast<u64>(value.GetSize()))) return false;
    return SerializeElements(archive, value.GetData(), value.GetSize());
  }

  static bool Read(BinaryReader& archive, Array<T>& value) {
    u64 encoded{0};

    if (!Deserialize(archive, encoded)) return false;

    if (encoded > kUSizeMax / sizeof(T)) {
      return archive.Fail(ArchiveError::Overflow);
    }

    const auto count{static_cast<usize>(encoded)};
    auto* allocator{archive.GetAllocator()};
    if (count != 0 && allocator == nullptr) {
      return archive.Fail(ArchiveError::MissingAllocator);
    }

    // Check the encoded count against the bytes remaining before reserving
    // storage.
    // Booleans use one byte and are validated individually.
    if constexpr (Scalar<T> || BulkElement<T>) {
      constexpr usize kEncodedSize{is_same_v<T, bool> ? sizeof(u8) : sizeof(T)};
      if (count > archive.GetRemainingSize() / kEncodedSize) {
        return archive.Fail(ArchiveError::OutOfBounds);
      }
    }

    if (!archive.ClaimCollection(count, sizeof(T))) return false;

    auto decoded{Array<T>::WithCapacity(allocator, count)};
    if constexpr (BulkElement<T>) {
      decoded.Resize(count);
      if (!DeserializeElements(archive, decoded.GetData(), count)) {
        return false;
      }
    } else {
      for (usize i{0}; i < count; ++i) {
        auto& element{decoded.EmplaceLast()};
        if (!Deserialize(archive, element)) return false;
      }
    }

    value = std::move(decoded);
    return true;
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_CORE_SERIALIZATION_ARRAY_SERIALIZATION_H_
