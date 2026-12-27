// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_STRING_SERIALIZATION_H_
#define COMET_CORE_SERIALIZATION_STRING_SERIALIZATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <bit>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/serialization/serialization.h"
#include "comet/core/string/fixed_text.h"
#include "comet/core/string/tstring.h"
#include "comet/core/string/unicode.h"
#include "comet/core/type_trait.h"

namespace comet {
namespace serialization {
// Preserve narrow code units, including individual UTF-8 continuation bytes.
template <>
struct SerializationTraits<schar> {
  static constexpr bool kUseNativeArrayLayout{true};

  template <typename A>
  static bool Write(A& archive, schar value) {
    return Serialize(archive, std::bit_cast<u8>(value));
  }

  static bool Read(BinaryReader& archive, schar& value) {
    u8 encoded{0};
    if (!Deserialize(archive, encoded)) return false;

    value = std::bit_cast<schar>(encoded);
    return true;
  }
};

// Preserve wide code units using a fixed 32-bit serialized representation.
// Reject values that cannot fit in the destination native code unit.
template <>
struct SerializationTraits<wchar> {
  template <typename A>
  static bool Write(A& archive, wchar value) {
    using UnsignedChar = make_unsigned_t<wchar>;
    return Serialize(
        archive, static_cast<u32>(std::bit_cast<UnsignedChar>(value)));
  }

  static bool Read(BinaryReader& archive, wchar& value) {
    using UnsignedChar = make_unsigned_t<wchar>;

    u32 encoded{0};
    if (!Deserialize(archive, encoded)) return false;

    if (encoded > kUnsignedWCharMax) {
      return archive.Fail(ArchiveError::InvalidValue);
    }

    value = std::bit_cast<wchar>(static_cast<UnsignedChar>(encoded));
    return true;
  }
};

namespace string_detail {
// Validate native text and measure its UTF-8 payload before writing.
template <typename A, typename Char>
bool ValidateAndGetUtf8Size(
    A& archive, const Char* data, usize length, usize& size) {
  usize byte_count{0};

  for (usize i{0}; i < length;) {
    u32 code{0};
    if (!unicode::DecodeNative(data, length, i, code)) {
      return archive.Fail(ArchiveError::InvalidValue);
    }

    if constexpr (sizeof(Char) != 1) {
      const auto count{unicode::GetUtf8Size(code)};

      if (count > kUSizeMax - byte_count) {
        return archive.Fail(ArchiveError::Overflow);
      }

      byte_count += count;
    }
  }

  if constexpr (sizeof(Char) == 1) byte_count = length;

  // Reserve kInvalidSize for an unread or uncomputed size.
  if (byte_count == kInvalidSize) return archive.Fail(ArchiveError::Overflow);

  size = byte_count;
  return true;
}

template <typename A, typename Char>
bool WriteUtf8Payload(A& archive, const Char* data, usize length, usize size) {
  if constexpr (sizeof(Char) == 1) {
    return archive.WriteBytes(data, size);
  } else if constexpr (is_same_v<A, SizeArchive>) {
    return archive.WriteBytes(nullptr, size);
  } else {
    for (usize i{0}; i < length;) {
      u32 code{0};
      if (!unicode::DecodeNative(data, length, i, code)) {
        return archive.Fail(ArchiveError::InvalidValue);
      }

      u8 bytes[unicode::kUtf8MaxByteCount]{};
      const auto count{unicode::EncodeUtf8(code, bytes)};
      if (!archive.WriteBytes(bytes, count)) return false;
    }

    return true;
  }
}

// Validate UTF-8 and count destination code units.
template <typename Char>
bool ValidateAndGetNativeLength(
    BinaryReader& archive, const u8* data, usize size, usize& length) {
  usize unit_count{0};

  for (usize i{0}; i < size;) {
    u32 code{0};
    if (!unicode::DecodeUtf8(data, size, i, code)) {
      return archive.Fail(ArchiveError::InvalidValue);
    }

    if constexpr (sizeof(Char) != 1) {
      unit_count += unicode::GetWideLength(code);
    }
  }

  if constexpr (sizeof(Char) == 1) unit_count = size;

  length = unit_count;
  return true;
}

// Validate the entire payload before modifying destination storage.
template <typename Char>
bool ReadTextView(
    BinaryReader& archive, const u8*& data, usize& size, usize& length) {
  static_assert(is_same_v<Char, schar> || is_same_v<Char, wchar>);

  u64 encoded{0};
  if (!Deserialize(archive, encoded)) return false;

  if (encoded > archive.GetRemainingSize()) {
    return archive.Fail(ArchiveError::OutOfBounds);
  }

  // The size prefix has already been consumed, so size is below kInvalidSize.
  size = static_cast<usize>(encoded);
  if (!archive.ReadView(data, size)) return false;

  return ValidateAndGetNativeLength<Char>(archive, data, size, length);
}

// Convert a previously validated, stable UTF-8 payload.
template <typename Char>
bool DecodeText(
    BinaryReader& archive, const u8* data, usize size, Char* output) {
  if constexpr (sizeof(Char) == 1) {
    if (size != 0) memory::MoveMemory(output, data, size);
  } else {
    usize out{0};

    for (usize i{0}; i < size;) {
      u32 code{0};
      if (!unicode::DecodeUtf8(data, size, i, code)) {
        return archive.Fail(ArchiveError::InvalidValue);
      }

      out += unicode::EncodeWide(code, output + out);
    }
  }

  return true;
}
}  // namespace string_detail

// Serialize an explicit-length text buffer as length-prefixed UTF-8.
template <typename A, typename Char>
bool SerializeText(A& archive, const Char* data, usize length) {
  static_assert(is_same_v<Char, schar> || is_same_v<Char, wchar>);

  if (!archive.IsValid()) return false;

  if (data == nullptr && length != 0) {
    return archive.Fail(ArchiveError::InvalidBuffer);
  }

  usize size{kInvalidSize};
  if (!string_detail::ValidateAndGetUtf8Size(archive, data, length, size)) {
    return false;
  }

  COMET_ASSERT(
      size != kInvalidSize, "SerializeText", "uninitialized UTF-8 size");

  if (!Serialize(archive, static_cast<u64>(size))) return false;

  return string_detail::WriteUtf8Payload(archive, data, length, size);
}

// Decode into caller-owned storage. Capacity includes the null terminator.
template <typename Char>
bool DeserializeText(
    BinaryReader& archive, Char* data, usize capacity, usize& length) {
  if (data == nullptr || capacity == 0) {
    return archive.Fail(ArchiveError::InvalidBuffer);
  }

  const u8* encoded{nullptr};
  usize size{kInvalidSize};
  usize decoded_length{kInvalidSize};
  if (!string_detail::ReadTextView<Char>(
          archive, encoded, size, decoded_length)) {
    return false;
  }

  COMET_ASSERT(
      size != kInvalidSize && decoded_length != kInvalidSize, "DeserializeText",
      "uninitialized text size or length");

  if (decoded_length >= capacity) {
    return archive.Fail(ArchiveError::OutOfBounds);
  }

  if (!string_detail::DecodeText(archive, encoded, size, data)) return false;

  data[decoded_length] = Char{};
  length = decoded_length;
  return true;
}

template <typename Char, usize N>
struct SerializationTraits<BasicFixedText<Char, N>> {
  template <typename A>
  static bool Write(A& archive, const BasicFixedText<Char, N>& text) {
    if (text.length > N) return archive.Fail(ArchiveError::OutOfBounds);

    // Preserve arbitrary narrow code units, including truncated shader names.
    if constexpr (is_same_v<Char, schar>) {
      return Serialize(archive, static_cast<u64>(text.length)) &&
             archive.WriteBytes(text.data, text.length);
    }

    return SerializeText(archive, text.data, text.length);
  }

  static bool Read(BinaryReader& reader, BasicFixedText<Char, N>& text) {
    if constexpr (is_same_v<Char, schar>) {
      u64 length{0};
      if (!Deserialize(reader, length)) return false;
      if (length > N) return reader.Fail(ArchiveError::OutOfBounds);

      if (!reader.ReadBytes(text.data, static_cast<usize>(length))) {
        return false;
      }

      text.length = static_cast<usize>(length);
      text.data[text.length] = '\0';
      return true;
    }

    return DeserializeText(reader, text.data, N + 1, text.length);
  }
};

template <>
struct SerializationTraits<TString> {
  template <typename A>
  static bool Write(A& archive, const TString& value) {
    return SerializeText(archive, value.GetCTStr(), value.GetLength());
  }

  static bool Read(BinaryReader& archive, TString& value) {
    const u8* data{nullptr};
    usize size{kInvalidSize};
    usize length{kInvalidSize};
    if (!string_detail::ReadTextView<tchar>(archive, data, size, length)) {
      return false;
    }

    COMET_ASSERT(
        size != kInvalidSize && length != kInvalidSize,
        "SerializationTraits<TString>::Read",
        "uninitialized text size or length");

    if (length >= kUSizeMax / kTCharSize) {
      return archive.Fail(ArchiveError::Overflow);
    }

    if (!archive.ClaimCollection(length, kTCharSize)) return false;

    if (length > kSSOCapacityThreshold &&
        !archive.ClaimCollection(1, kTCharSize)) {
      return false;
    }

    if (length > kSSOCapacityThreshold && archive.GetAllocator() == nullptr) {
      return archive.Fail(ArchiveError::MissingAllocator);
    }

    auto decoded{TString::WithAllocator(archive.GetAllocator())};
    decoded.Resize(length);
    if (!string_detail::DecodeText(archive, data, size, decoded.GetTStr())) {
      return false;
    }

    value = std::move(decoded);
    return true;
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_CORE_SERIALIZATION_STRING_SERIALIZATION_H_
