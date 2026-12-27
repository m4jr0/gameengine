// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_SERIALIZATION_H_
#define COMET_CORE_SERIALIZATION_SERIALIZATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <bit>
#include <type_traits>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/reflection/reflection.h"
#include "comet/core/serialization/archive.h"
#include "comet/core/type_trait.h"

namespace comet {
namespace serialization {
template <typename T>
struct SerializationTraits {};

template <typename T>
concept Scalar = is_same_v<T, bool> ||
                 is_same_v<T, s8> ||
                 is_same_v<T, s16> ||
                 is_same_v<T, s32> ||
                 is_same_v<T, s64> ||
                 is_same_v<T, u8> ||
                 is_same_v<T, u16> ||
                 is_same_v<T, u32> ||
                 is_same_v<T, u64> ||
                 is_same_v<T, f32> ||
                 is_same_v<T, f64>;

template <typename T>
concept HasCustomReader =
    !Scalar<T> && requires(BinaryReader& archive, T& value) {
      SerializationTraits<T>::Read(archive, value);
    };

template <typename A, typename T>
concept HasCustomWriter = !Scalar<T> && requires(A& archive, const T& value) {
  SerializationTraits<T>::Write(archive, value);
};

template <typename A, typename T>
bool Serialize(A& archive, const T& value);

template <typename T>
bool Deserialize(BinaryReader& archive, T& value);

// Explicitly select a serializable type.
template <typename T>
struct SerializeAs {
  template <typename A>
  static bool Write(A& archive, const T& value) {
    return Serialize(archive, value);
  }

  static bool Read(BinaryReader& reader, T& value) {
    return Deserialize(reader, value);
  }
};

namespace serialization_detail {
template <typename A, typename T>
bool SerializeCustom(A& archive, const T& value) {
  if (!SerializationTraits<T>::Write(archive, value)) {
    return archive.Fail(ArchiveError::InvalidValue);
  }

  return archive.IsValid();
}

template <typename A, typename T>
bool SerializeBool(A& archive, const T& value) {
  const u8 byte{static_cast<u8>(value)};
  return archive.WriteBytes(&byte, 1);
}

template <typename A, typename T>
bool SerializeF32(A& archive, const T& value) {
  return Serialize(archive, std::bit_cast<u32>(value));
}

template <typename A, typename T>
bool SerializeF64(A& archive, const T& value) {
  return Serialize(archive, std::bit_cast<u64>(value));
}

template <typename A, typename T>
bool SerializeInteger(A& archive, const T& value) {
  using U = make_unsigned_t<T>;
  const auto bits{static_cast<U>(value)};
  u8 bytes[sizeof(T)]{};

  for (usize i{0}; i < sizeof(T); ++i) {
    bytes[i] = static_cast<u8>(bits >> (i * kCharBit));
  }

  return archive.WriteBytes(bytes, sizeof(T));
}

template <typename A, typename T>
bool SerializeEnum(A& archive, const T& value) {
  return Serialize(archive, static_cast<underlying_type_t<T>>(value));
}

template <typename A, typename T>
bool SerializeReflected(A& archive, const T& value) {
  bool success{true};

  reflection::ForEachProperty<T>([&](const auto& property) {
    success = success && Serialize(archive, value.*property.member);
  });

  return success;
}

template <typename T>
bool DeserializeCustom(BinaryReader& archive, T& value) {
  if (!SerializationTraits<T>::Read(archive, value)) {
    return archive.Fail(ArchiveError::InvalidValue);
  }

  return archive.IsValid();
}

template <typename T>
bool DeserializeBool(BinaryReader& archive, T& value) {
  u8 byte{0};

  if (!archive.ReadBytes(&byte, 1)) return false;
  if (byte > 1) return archive.Fail(ArchiveError::InvalidValue);

  value = byte != 0;
  return true;
}

template <typename T>
bool DeserializeF32(BinaryReader& archive, T& value) {
  u32 bits{0};

  if (!Deserialize(archive, bits)) return false;

  value = std::bit_cast<f32>(bits);
  return true;
}

template <typename T>
bool DeserializeF64(BinaryReader& archive, T& value) {
  u64 bits{0};

  if (!Deserialize(archive, bits)) return false;

  value = std::bit_cast<f64>(bits);
  return true;
}

template <typename T>
bool DeserializeInteger(BinaryReader& archive, T& value) {
  using U = make_unsigned_t<T>;
  u8 bytes[sizeof(T)]{};

  if (!archive.ReadBytes(bytes, sizeof(T))) return false;

  U bits{0};

  for (usize i{0}; i < sizeof(T); ++i) {
    bits =
        static_cast<U>(bits | (static_cast<u64>(bytes[i]) << (i * kCharBit)));
  }

  value = std::bit_cast<T>(bits);
  return true;
}

template <typename T>
bool DeserializeEnum(BinaryReader& archive, T& value) {
  static_assert(
      !is_convertible_v<T, underlying_type_t<T>>,
      "unscoped enums require explicit serialization traits");

  underlying_type_t<T> encoded{};

  if (!Deserialize(archive, encoded)) return false;

  value = static_cast<T>(encoded);
  return true;
}

template <typename T>
bool DeserializeReflected(BinaryReader& archive, T& value) {
  bool success{true};

  reflection::ForEachProperty<T>([&](const auto& property) {
    success = success && Deserialize(archive, value.*property.member);
  });

  return success;
}
}  // namespace serialization_detail

template <typename A, typename T>
bool Serialize(A& archive, const T& value) {
  if (!archive.IsValid()) return false;

  if constexpr (HasCustomWriter<A, T>) {
    return serialization_detail::SerializeCustom(archive, value);
  } else if constexpr (is_same_v<T, bool>) {
    return serialization_detail::SerializeBool(archive, value);
  } else if constexpr (is_same_v<T, f32>) {
    return serialization_detail::SerializeF32(archive, value);
  } else if constexpr (is_same_v<T, f64>) {
    return serialization_detail::SerializeF64(archive, value);
  } else if constexpr (Scalar<T>) {
    return serialization_detail::SerializeInteger(archive, value);
  } else if constexpr (is_enum_v<T>) {
    return serialization_detail::SerializeEnum(archive, value);
  } else if constexpr (reflection::Reflected<T>) {
    return serialization_detail::SerializeReflected(archive, value);
  } else {
    static_assert(always_false_v<T>, "unsupported serialization type");
    return false;
  }
}

template <typename T>
bool Deserialize(BinaryReader& archive, T& value) {
  if (!archive.IsValid()) return false;

  // Only built-in scalar and enum reads are leaves. A custom reader can
  // deserialize nested values even for an enum, so charge it one level
  // against the reader's recursion limit just like a reflected record.
  constexpr bool kComposite{
      HasCustomReader<T> || (!Scalar<T> && !is_enum_v<T>)};

  BinaryReader::DepthGuard<kComposite> guard{archive};
  if (!guard.IsValid()) return false;

  if constexpr (HasCustomReader<T>) {
    return serialization_detail::DeserializeCustom(archive, value);
  } else if constexpr (is_same_v<T, bool>) {
    return serialization_detail::DeserializeBool(archive, value);
  } else if constexpr (is_same_v<T, f32>) {
    return serialization_detail::DeserializeF32(archive, value);
  } else if constexpr (is_same_v<T, f64>) {
    return serialization_detail::DeserializeF64(archive, value);
  } else if constexpr (Scalar<T>) {
    return serialization_detail::DeserializeInteger(archive, value);
  } else if constexpr (is_enum_v<T>) {
    return serialization_detail::DeserializeEnum(archive, value);
  } else if constexpr (reflection::Reflected<T>) {
    return serialization_detail::DeserializeReflected(archive, value);
  } else {
    static_assert(always_false_v<T>, "unsupported deserialization type");
    return false;
  }
}

// Booleans use one byte on the wire.
// Read each byte to reject values other than 0 and 1 before storing them in
// native bool objects.
template <typename T>
concept BulkScalar =
    Scalar<T> &&
    !is_same_v<T, bool> &&
    is_trivially_copyable_v<T> &&
    (std::endian::native == std::endian::little || sizeof(T) == 1);

template <typename T>
concept NativeArrayElement = is_trivially_copyable_v<T> && requires {
  requires SerializationTraits<T>::kUseNativeArrayLayout;
};

template <typename T>
concept BulkElement = BulkScalar<T> || NativeArrayElement<T>;

template <typename A, typename T>
bool SerializeElements(A& archive, const T* data, usize count) {
  if constexpr (
      BulkElement<T> &&
      (is_same_v<A, BinaryWriter> || is_same_v<A, SizeArchive>)) {
    if (count > kUSizeMax / sizeof(T)) {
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
  if constexpr (BulkElement<T>) {
    if (count > kUSizeMax / sizeof(T)) {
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

// Decode a complete object before publishing it.
// The reader is not rolled back on failure.
template <typename T>
  requires(is_default_constructible_v<T> && is_nothrow_move_assignable_v<T>)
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
