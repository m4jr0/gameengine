// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_SERIALIZATION_H_
#define COMET_CORE_SERIALIZATION_SERIALIZATION_H_

#include <bit>
#include <limits>
#include <type_traits>
#include <utility>

#include "comet/core/reflection/reflection.h"
#include "comet/core/serialization/archive.h"
#include "comet/core/serialization/serialization_traits.h"

namespace comet {
namespace serialization {
template <typename T>
concept Scalar = std::is_same_v<T, bool> || std::is_same_v<T, s8> ||
    std::is_same_v<T, s16> || std::is_same_v<T, s32> ||
    std::is_same_v<T, s64> || std::is_same_v<T, u8> ||
    std::is_same_v<T, u16> || std::is_same_v<T, u32> ||
    std::is_same_v<T, u64> || std::is_same_v<T, f32> ||
    std::is_same_v<T, f64>;

template <typename A, typename T>
bool Serialize(A& archive, const T& value) {
  if (!archive.IsValid()) return false;

  if constexpr (requires { SerializationTraits<T>::Write(archive, value); }) {
    if (!SerializationTraits<T>::Write(archive, value)) {
      return archive.Fail(ArchiveError::InvalidValue);
    }
    return archive.IsValid();
  } else if constexpr (std::is_same_v<T, bool>) {
    const u8 byte{static_cast<u8>(value)};
    return archive.WriteBytes(&byte, 1);
  } else if constexpr (std::is_same_v<T, f32>) {
    static_assert(std::numeric_limits<f32>::is_iec559);
    return Serialize(archive, std::bit_cast<u32>(value));
  } else if constexpr (std::is_same_v<T, f64>) {
    static_assert(std::numeric_limits<f64>::is_iec559);
    return Serialize(archive, std::bit_cast<u64>(value));
  } else if constexpr (Scalar<T>) {
    using U = std::make_unsigned_t<T>;
    const auto bits{static_cast<U>(value)};
    u8 bytes[sizeof(T)]{};
    for (usize i{0}; i < sizeof(T); ++i) {
      bytes[i] = static_cast<u8>(bits >> (i * 8));
    }
    return archive.WriteBytes(bytes, sizeof(T));
  } else if constexpr (std::is_enum_v<T>) {
    return Serialize(archive, static_cast<std::underlying_type_t<T>>(value));
  } else if constexpr (reflection::Reflected<T>) {
    bool success{true};
    reflection::ForEachProperty<T>([&](const auto& property) {
      success = success && Serialize(archive, value.*property.member);
    });
    return success;
  } else {
    static_assert(Scalar<T>, "unsupported serialization type");
  }
}

template <typename T>
bool Deserialize(BinaryReader& archive, T& value) {
  if (!archive.IsValid()) return false;

  // Bound recursive composite traversal without charging scalar fast paths.
  if constexpr (!Scalar<T> && !std::is_enum_v<T>) {
    if (!archive.EnterValue()) return false;
  }
  struct DepthGuard {
    BinaryReader& archive;
    ~DepthGuard() {
      if constexpr (!Scalar<T> && !std::is_enum_v<T>) archive.LeaveValue();
    }
  } guard{archive};

  if constexpr (requires { SerializationTraits<T>::Read(archive, value); }) {
    if (!SerializationTraits<T>::Read(archive, value)) {
      return archive.Fail(ArchiveError::InvalidValue);
    }
    return archive.IsValid();
  } else if constexpr (std::is_same_v<T, bool>) {
    u8 byte{0};
    if (!archive.ReadBytes(&byte, 1)) return false;
    if (byte > 1) return archive.Fail(ArchiveError::InvalidValue);
    value = byte != 0;
    return true;
  } else if constexpr (std::is_same_v<T, f32>) {
    static_assert(std::numeric_limits<f32>::is_iec559);
    u32 bits{0};
    if (!Deserialize(archive, bits)) return false;
    value = std::bit_cast<f32>(bits);
    return true;
  } else if constexpr (std::is_same_v<T, f64>) {
    static_assert(std::numeric_limits<f64>::is_iec559);
    u64 bits{0};
    if (!Deserialize(archive, bits)) return false;
    value = std::bit_cast<f64>(bits);
    return true;
  } else if constexpr (Scalar<T>) {
    using U = std::make_unsigned_t<T>;
    u8 bytes[sizeof(T)]{};
    if (!archive.ReadBytes(bytes, sizeof(T))) return false;
    U bits{0};
    for (usize i{0}; i < sizeof(T); ++i) {
      bits = static_cast<U>(bits | (static_cast<u64>(bytes[i]) << (i * 8)));
    }
    value = std::bit_cast<T>(bits);
    return true;
  } else if constexpr (std::is_enum_v<T>) {
    static_assert(!std::is_convertible_v<T, std::underlying_type_t<T>>,
                  "unscoped enums require explicit serialization traits");
    std::underlying_type_t<T> encoded{};
    if (!Deserialize(archive, encoded)) return false;
    value = static_cast<T>(encoded);
    return true;
  } else if constexpr (reflection::Reflected<T>) {
    bool success{true};
    reflection::ForEachProperty<T>([&](const auto& property) {
      success = success && Deserialize(archive, value.*property.member);
    });
    return success;
  } else {
    static_assert(Scalar<T>, "unsupported deserialization type");
  }
}

// Only bypass scalar traversal when the native representation is the wire
// representation and no custom serializer overrides it.
template <typename T>
concept BulkScalar = Scalar<T> && !std::is_same_v<T, bool> &&
    std::is_trivially_copyable_v<T> &&
    (std::endian::native == std::endian::little || sizeof(T) == 1) &&
    (!std::is_floating_point_v<T> || std::numeric_limits<T>::is_iec559) &&
    (!requires(BinaryWriter& writer, const T& value) {
      SerializationTraits<T>::Write(writer, value);
    }) &&
    (!requires(SizeArchive& archive, const T& value) {
      SerializationTraits<T>::Write(archive, value);
    }) &&
    (!requires(BinaryReader& reader, T& value) {
      SerializationTraits<T>::Read(reader, value);
    });

template <typename A, typename T>
bool SerializeElements(A& archive, const T* data, usize count) {
  if constexpr (BulkScalar<T> &&
                (std::is_same_v<A, BinaryWriter> ||
                 std::is_same_v<A, SizeArchive>)) {
    if (count > std::numeric_limits<usize>::max() / sizeof(T)) {
      return archive.Fail(ArchiveError::Overflow);
    }
    return archive.WriteBytes(data, count * sizeof(T));
  } else {
    for (usize i{0}; i < count; ++i) {
      if (!Serialize(archive, data[i])) return false;
    }
    return archive.IsValid();
  }
}

template <typename T>
bool DeserializeElements(BinaryReader& archive, T* data, usize count) {
  if constexpr (BulkScalar<T>) {
    if (count > std::numeric_limits<usize>::max() / sizeof(T)) {
      return archive.Fail(ArchiveError::Overflow);
    }
    return archive.ReadBytes(data, count * sizeof(T));
  } else {
    for (usize i{0}; i < count; ++i) {
      if (!Deserialize(archive, data[i])) return false;
    }
    return archive.IsValid();
  }
}

// Decode a complete object before publishing it. The reader is not rolled
// back on failure. Use a nonthrowing move assignment for the commit.
template <typename T>
  requires (std::is_default_constructible_v<T> &&
            std::is_nothrow_move_assignable_v<T>)
bool DeserializeExact(BinaryReader& archive, T& value) {
  if (!archive.IsValid()) return false;
  T decoded{};
  if (!Deserialize(archive, decoded)) return false;
  if (archive.GetRemainingSize() != 0) {
    return archive.Fail(ArchiveError::TrailingBytes);
  }
  value = std::move(decoded);
  return true;
}

template <typename T>
bool GetSerializedSize(const T& value, usize& size) {
  SizeArchive archive{};
  if (!Serialize(archive, value)) return false;
  size = archive.GetOffset();
  return true;
}
}  // namespace serialization
}  // namespace comet

#endif  // COMET_CORE_SERIALIZATION_SERIALIZATION_H_
