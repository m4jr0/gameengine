// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_CONTAINER_SERIALIZATION_H_
#define COMET_CORE_SERIALIZATION_CONTAINER_SERIALIZATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/bitset.h"
#include "comet/core/container/map.h"
#include "comet/core/container/ordered_set.h"
#include "comet/core/container/ring_queue.h"
#include "comet/core/math/math_scalar.h"
#include "comet/core/serialization/fixed_serialization.h"
#include "comet/core/serialization/serialization.h"

namespace comet {
namespace serialization {
namespace container_detail {
inline bool ReadCount(BinaryReader& archive, usize& count) {
  u64 encoded{0};
  if (!Deserialize(archive, encoded)) return false;

  // Reserve kInvalidSize for an unread count.
  if (encoded >= kInvalidSize) {
    return archive.Fail(ArchiveError::Overflow);
  }

  if (encoded != 0 && archive.GetAllocator() == nullptr) {
    return archive.Fail(ArchiveError::MissingAllocator);
  }

  count = static_cast<usize>(encoded);
  return true;
}

template <typename T>
bool ClaimHashTableStorage(BinaryReader& archive, usize count) {
  // Keep entry counts exact in the hash table's f32 capacity calculation.
  // With the default load factor of 1, reserve one bucket per entry.
  if (count > kF32MaxConsecutiveInteger) {
    return archive.Fail(ArchiveError::LimitExceeded);
  }

  // Account for entries, bucket array headers and up to one extra entry's
  // worth of storage per element due to geometric bucket growth.
  return archive.ClaimCollection(count, sizeof(T)) &&
         archive.ClaimStorage(count, sizeof(Array<T>)) &&
         archive.ClaimStorage(count, sizeof(T));
}

template <typename A, typename C>
bool WriteEntries(A& archive, const C& value, usize count) {
  if (!Serialize(archive, static_cast<u64>(count))) return false;

  for (const auto& entry : value) {
    if (!Serialize(archive, entry)) return false;
  }

  return true;
}
}  // namespace container_detail

template <typename K, typename V, typename H>
struct SerializationTraits<Map<K, V, H>> {
  using Container = Map<K, V, H>;

  template <typename A>
  static bool Write(A& archive, const Container& value) {
    return container_detail::WriteEntries(archive, value,
                                          value.GetEntryCount());
  }

  static bool Read(BinaryReader& archive, Container& value) {
    usize count{kInvalidSize};

    if (!container_detail::ReadCount(archive, count) ||
        !container_detail::ClaimHashTableStorage<Pair<K, V>>(archive, count)) {
      return false;
    }

    COMET_ASSERT(count != kInvalidSize, "SerializationTraits<Map>::Read",
                 "uninitialized entry count");

    auto decoded{Container::WithCapacity(archive.GetAllocator(), count)};

    for (usize i{0}; i < count; ++i) {
      Pair<K, V> entry{};

      if (!Deserialize(archive, entry)) return false;

      if (decoded.IsContained(H::GetHashable(entry))) {
        return archive.Fail(ArchiveError::InvalidValue);
      }

      decoded.Set(std::move(entry.key), std::move(entry.value));
    }

    value = std::move(decoded);
    return true;
  }
};

template <typename T, typename H>
struct SerializationTraits<HashSet<T, H>> {
  using Container = HashSet<T, H>;

  template <typename A>
  static bool Write(A& archive, const Container& value) {
    return container_detail::WriteEntries(archive, value,
                                          value.GetEntryCount());
  }

  static bool Read(BinaryReader& archive, Container& value) {
    usize count{kInvalidSize};

    if (!container_detail::ReadCount(archive, count) ||
        !container_detail::ClaimHashTableStorage<T>(archive, count)) {
      return false;
    }

    COMET_ASSERT(count != kInvalidSize, "SerializationTraits<HashSet>::Read",
                 "uninitialized entry count");

    auto decoded{Container::WithCapacity(archive.GetAllocator(), count)};

    for (usize i{0}; i < count; ++i) {
      T element{};

      if (!Deserialize(archive, element)) return false;

      if (decoded.IsContained(H::GetHashable(element))) {
        return archive.Fail(ArchiveError::InvalidValue);
      }

      decoded.Add(std::move(element));
    }

    value = std::move(decoded);
    return true;
  }
};

template <typename T, typename H>
struct SerializationTraits<OrderedSet<T, H>> {
  using Container = OrderedSet<T, H>;
  using Entry = Pair<HashValue, Array<usize>>;

  template <typename A>
  static bool Write(A& archive, const Container& value) {
    return container_detail::WriteEntries(archive, value, value.GetSize());
  }

  static bool Read(BinaryReader& archive, Container& value) {
    usize count{kInvalidSize};

    // Account for ordered elements, the lookup table and its index arrays
    // (including geometric growth).
    if (!container_detail::ReadCount(archive, count) ||
        !archive.ClaimCollection(count, sizeof(T)) ||
        !container_detail::ClaimHashTableStorage<Entry>(archive, count) ||
        !archive.ClaimStorage(count, 2 * sizeof(usize))) {
      return false;
    }

    COMET_ASSERT(count != kInvalidSize, "SerializationTraits<OrderedSet>::Read",
                 "uninitialized entry count");

    auto decoded{Container::WithCapacity(archive.GetAllocator(), count)};

    for (usize i{0}; i < count; ++i) {
      T element{};

      if (!Deserialize(archive, element)) return false;

      if (decoded.IsContained(element)) {
        return archive.Fail(ArchiveError::InvalidValue);
      }

      decoded.Add(std::move(element));
    }
    value = std::move(decoded);
    return true;
  }
};

template <typename T>
struct SerializationTraits<RingQueue<T>> {
  template <typename A>
  static bool Write(A& archive, const RingQueue<T>& value) {
    if (!Serialize(archive, static_cast<u64>(value.GetCapacity())) ||
        !Serialize(archive, static_cast<u64>(value.GetSize()))) {
      return false;
    }

    for (usize i{0}; i < value.GetSize(); ++i) {
      if (!Serialize(archive, value.Get(i))) return false;
    }

    return true;
  }

  static bool Read(BinaryReader& archive, RingQueue<T>& value) {
    usize capacity{kInvalidSize};
    usize count{kInvalidSize};

    if (!container_detail::ReadCount(archive, capacity) ||
        !container_detail::ReadCount(archive, count)) {
      return false;
    }

    COMET_ASSERT(capacity != kInvalidSize && count != kInvalidSize,
                 "SerializationTraits<RingQueue>::Read",
                 "uninitialized capacity or count");

    if (count > capacity) return archive.Fail(ArchiveError::InvalidValue);
    if (!archive.ClaimCollection(capacity, sizeof(T))) return false;

    RingQueue<T> decoded{};
    if (capacity != 0) {
      decoded = RingQueue<T>{archive.GetAllocator(), capacity};
    }

    for (usize i{0}; i < count; ++i) {
      T element{};
      if (!Deserialize(archive, element)) return false;

      if (!decoded.TryPush(std::move(element))) {
        return archive.Fail(ArchiveError::InvalidValue);
      }
    }

    value = std::move(decoded);
    return true;
  }
};

template <>
struct SerializationTraits<Bitset> {
  template <typename A>
  static bool Write(A& archive, const Bitset& value) {
    const auto count{value.GetSize()};

    if (!Serialize(archive, static_cast<u64>(count))) return false;

    for (usize i{0}; i < count;) {
      u8 byte{0};

      for (usize bit{0}; bit < kCharBit && i < count; ++bit, ++i) {
        if (value.Test(i)) byte |= static_cast<u8>(1u << bit);
      }

      if (!Serialize(archive, byte)) return false;
    }

    return true;
  }

  static bool Read(BinaryReader& archive, Bitset& value) {
    usize count{kInvalidSize};

    if (!container_detail::ReadCount(archive, count)) return false;

    COMET_ASSERT(count != kInvalidSize, "SerializationTraits<Bitset>::Read",
                 "uninitialized bit count");

    // Prevent overflow when Bitset rounds up to whole storage words.
    constexpr usize kWordBitCount{sizeof(Bitset::Word) * kCharBit};
    if (count > kUSizeMax - (kWordBitCount - 1)) {
      return archive.Fail(ArchiveError::Overflow);
    }

    const auto bytes{math::DivideRoundUp(count, kCharBit)};
    const u8* data{nullptr};
    if (!archive.ReadView(data, bytes)) return false;

    const auto remaining_bits{count % kCharBit};
    if (remaining_bits != 0 && (data[bytes - 1] >> remaining_bits) != 0) {
      return archive.Fail(ArchiveError::InvalidValue);
    }

    if (!archive.ClaimCollection(Bitset::GetWordCountFromBitCount(count),
                                 sizeof(Bitset::Word))) {
      return false;
    }

    auto decoded{Bitset::WithSize(archive.GetAllocator(), count)};
    for (usize i{0}; i < count; ++i) {
      if ((data[i / kCharBit] & (1u << (i % kCharBit))) != 0) {
        decoded.Set(i);
      }
    }

    value = std::move(decoded);
    return true;
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_CORE_SERIALIZATION_CONTAINER_SERIALIZATION_H_
