// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_STRING_SERIALIZATION_H_
#define COMET_CORE_SERIALIZATION_STRING_SERIALIZATION_H_

#include <bit>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>

#include "comet/core/serialization/serialization.h"
#include "comet/core/string/tstring.h"
#include "comet/core/string/unicode.h"
#include "comet/core/type_trait.h"

namespace comet {
namespace serialization {
// Preserve narrow code units, including individual UTF-8 continuation bytes.
template <>
struct SerializationTraits<schar> {
  template <typename A>
  static bool Write(A& archive, schar value) {
    return Serialize(archive, std::bit_cast<u8>(value));
  }

  static bool Read(BinaryReader& archive, schar& value) {
    u8 encoded{};
    if (!Deserialize(archive, encoded)) return false;

    value = std::bit_cast<schar>(encoded);
    return true;
  }
};

// Preserve wide code units using a fixed 32-bit wire representation.
// Reject values that cannot fit in the destination native code unit.
template <>
struct SerializationTraits<wchar> {
  template <typename A>
  static bool Write(A& archive, wchar value) {
    using UnsignedChar = make_unsigned_t<wchar>;
    return Serialize(archive,
                     static_cast<u32>(std::bit_cast<UnsignedChar>(value)));
  }

  static bool Read(BinaryReader& archive, wchar& value) {
    using UnsignedChar = make_unsigned_t<wchar>;

    u32 encoded{};
    if (!Deserialize(archive, encoded)) return false;

    if (encoded > std::numeric_limits<UnsignedChar>::max()) {
      return archive.Fail(ArchiveError::InvalidValue);
    }

    value = std::bit_cast<wchar>(static_cast<UnsignedChar>(encoded));
    return true;
  }
};

// Serialize an explicit-length text buffer as length-prefixed UTF-8.
template <typename A, typename Char>
bool SerializeText(A& archive, const Char* data, usize length) {
  static_assert(is_same_v<Char, schar> || is_same_v<Char, wchar>);

  if (!archive.IsValid()) return false;

  if (data == nullptr && length != 0) {
    return archive.Fail(ArchiveError::InvalidBuffer);
  }

  usize size{0};

  for (usize i{0}; i < length;) {
    u32 code{};
    if (!unicode::DecodeNative(data, length, i, code)) {
      return archive.Fail(ArchiveError::InvalidValue);
    }

    if constexpr (sizeof(Char) != 1) {
      const usize count{unicode::GetUtf8Size(code)};

      if (count > kUSizeMax - size) {
        return archive.Fail(ArchiveError::Overflow);
      }

      size += count;
    }
  }

  if constexpr (sizeof(Char) == 1) size = length;

  if (!Serialize(archive, static_cast<u64>(size))) return false;

  if constexpr (sizeof(Char) == 1) {
    return archive.WriteBytes(data, size);
  } else {
    if constexpr (is_same_v<A, SizeArchive>) {
      return archive.WriteBytes(nullptr, size);
    }

    for (usize i{0}; i < length;) {
      u32 code{};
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

namespace string_detail {
// Validate the entire payload before modifying destination storage.
template <typename Char>
bool ReadTextView(BinaryReader& archive, const u8*& data, usize& size,
                  usize& length) {
  static_assert(is_same_v<Char, schar> || is_same_v<Char, wchar>);

  u64 encoded{};
  if (!Deserialize(archive, encoded)) return false;

  if (encoded > archive.GetRemainingSize()) {
    return archive.Fail(ArchiveError::OutOfBounds);
  }

  size = static_cast<usize>(encoded);
  if (!archive.ReadView(data, size)) return false;

  length = 0;

  for (usize i{0}; i < size;) {
    const auto start{i};

    u32 code{};
    if (!unicode::DecodeUtf8(data, size, i, code)) {
      return archive.Fail(ArchiveError::InvalidValue);
    }

    if constexpr (sizeof(Char) == 1) {
      length += i - start;
    } else if constexpr (sizeof(Char) == 2) {
      length += code >= unicode::kSupplementaryMin ? 2 : 1;
    } else {
      ++length;
    }
  }

  return true;
}

// Convert a previously validated, stable UTF-8 payload.
template <typename Char>
bool DecodeText(BinaryReader& archive, const u8* data, usize size,
                Char* output) {
  if constexpr (sizeof(Char) == 1) {
    if (size != 0) memory::MoveMemory(output, data, size);
  } else {
    usize out{0};

    for (usize i{0}; i < size;) {
      u32 code{};
      if (!unicode::DecodeUtf8(data, size, i, code)) {
        return archive.Fail(ArchiveError::InvalidValue);
      }

      if constexpr (sizeof(Char) == 2) {
        if (code >= unicode::kSupplementaryMin) {
          code -= unicode::kSupplementaryMin;

          output[out++] =
              static_cast<Char>(unicode::kHighSurrogateMin +
                                (code >> unicode::kSurrogatePayloadBitCount));

          code = unicode::kLowSurrogateMin +
                 (code & unicode::kSurrogatePayloadMask);
        }
      }

      output[out++] = static_cast<Char>(code);
    }
  }

  return true;
}
}  // namespace string_detail

// Decode into caller-owned storage. Capacity includes the null terminator.
// Keep the input archive buffer separate from the destination buffer.
template <typename Char>
bool DeserializeText(BinaryReader& archive, Char* data, usize capacity,
                     usize& length) {
  if (data == nullptr || capacity == 0) {
    return archive.Fail(ArchiveError::InvalidBuffer);
  }

  const u8* encoded{nullptr};
  usize size{kInvalidSize};
  usize decoded_length{kInvalidSize};
  if (!string_detail::ReadTextView<Char>(archive, encoded, size,
                                         decoded_length)) {
    return false;
  }

  COMET_ASSERT(size != kInvalidSize && decoded_length != kInvalidSize,
               "DeserializeText", "uninitialized text size or length");

  if (decoded_length >= capacity) {
    return archive.Fail(ArchiveError::OutOfBounds);
  }

  if (!string_detail::DecodeText(archive, encoded, size, data)) return false;

  data[decoded_length] = Char{};
  length = decoded_length;
  return true;
}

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

    COMET_ASSERT(size != kInvalidSize && length != kInvalidSize,
                 "SerializationTraits<TString>::Read",
                 "uninitialized text size or length");

    if (length >= kUSizeMax / sizeof(tchar)) {
      return archive.Fail(ArchiveError::Overflow);
    }

    // Charge native storage including the terminator for heap strings.
    if (!archive.ClaimCollection(length, sizeof(tchar))) return false;

    if (length > kSSOCapacityThreshold &&
        !archive.ClaimCollection(1, sizeof(tchar))) {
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
