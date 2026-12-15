// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_STRING_SERIALIZATION_H_
#define COMET_CORE_SERIALIZATION_STRING_SERIALIZATION_H_

#include <utility>

#include "comet/core/serialization/serialization.h"
#include "comet/core/string/tstring.h"
#include "comet/core/string/unicode.h"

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
    using U = std::make_unsigned_t<wchar>;
    return Serialize(archive, static_cast<u32>(std::bit_cast<U>(value)));
  }

  static bool Read(BinaryReader& archive, wchar& value) {
    using U = std::make_unsigned_t<wchar>;
    u32 encoded{};
    if (!Deserialize(archive, encoded)) return false;
    if (encoded > std::numeric_limits<U>::max()) {
      return archive.Fail(ArchiveError::InvalidValue);
    }
    value = std::bit_cast<wchar>(static_cast<U>(encoded));
    return true;
  }
};

// tchar aliases schar or wchar and uses the corresponding specialization.

template <>
struct SerializationTraits<TString> {
  template <typename A>
  static bool Write(A& archive, const TString& value) {
    usize length{};
    for (usize i{0}; i < value.GetLength();) {
      u32 code{};
      if (!unicode::DecodeNative(value.GetCTStr(), value.GetLength(), i, code)) {
        return archive.Fail(ArchiveError::InvalidValue);
      }
      const usize count{sizeof(tchar) == 1 ? 0u :
          code < 0x80 ? 1u : code < 0x800 ? 2u : code < 0x10000 ? 3u : 4u};
      if (count > std::numeric_limits<usize>::max() - length) {
        return archive.Fail(ArchiveError::Overflow);
      }
      length += count;
    }
    if constexpr (sizeof(tchar) == 1) length = value.GetLength();
    if (!Serialize(archive, static_cast<u64>(length))) return false;
    if constexpr (sizeof(tchar) == 1) {
      return archive.WriteBytes(value.GetCTStr(), length);
    } else {
      for (usize i{0}; i < value.GetLength();) {
        u32 code{};
        if (!unicode::DecodeNative(value.GetCTStr(), value.GetLength(), i, code)) {
          return archive.Fail(ArchiveError::InvalidValue);
        }
        u8 bytes[4]{};
        const auto count{unicode::EncodeUtf8(code, bytes)};
        if (!archive.WriteBytes(bytes, count)) return false;
      }
      return true;
    }
  }

  static bool Read(BinaryReader& archive, TString& value) {
    u64 encoded{};
    if (!Deserialize(archive, encoded)) return false;
    if (encoded > archive.GetRemainingSize()) {
      return archive.Fail(ArchiveError::OutOfBounds);
    }
    const auto size{static_cast<usize>(encoded)};
    const u8* data{};
    if (!archive.ReadView(data, size)) return false;

    usize length{};
    for (usize i{0}; i < size;) {
      const auto start{i};
      u32 code{};
      if (!unicode::DecodeUtf8(data, size, i, code)) {
        return archive.Fail(ArchiveError::InvalidValue);
      }
      length += sizeof(tchar) == 1 ? i - start :
                sizeof(tchar) == 2 && code > 0xffff ? 2 : 1;
    }
    if (length >= std::numeric_limits<usize>::max() / sizeof(tchar)) {
      return archive.Fail(ArchiveError::Overflow);
    }
    // Charge native storage including the terminator for heap strings.
    if (!archive.ClaimCollection(length, sizeof(tchar))) return false;
    if (length > kSSOCapacityThreshold &&
        !archive.ClaimCollection(1, sizeof(tchar))) return false;

    if (length > kSSOCapacityThreshold && archive.GetAllocator() == nullptr) {
      return archive.Fail(ArchiveError::MissingAllocator);
    }
    auto decoded{TString::WithAllocator(archive.GetAllocator())};
    decoded.Resize(length);
    if constexpr (sizeof(tchar) == 1) {
      if (size != 0) std::memcpy(decoded.GetTStr(), data, size);
    } else {
      usize out{};
      for (usize i{0}; i < size;) {
        u32 code{};
        if (!unicode::DecodeUtf8(data, size, i, code)) {
          return archive.Fail(ArchiveError::InvalidValue);
        }
        if constexpr (sizeof(tchar) == 2) {
          if (code > 0xffff) {
            code -= 0x10000;
            decoded[out++] = static_cast<tchar>(0xd800 + (code >> 10));
            code = 0xdc00 + (code & 0x3ff);
          }
        }
        decoded[out++] = static_cast<tchar>(code);
      }
    }
    value = std::move(decoded);
    return true;
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_CORE_SERIALIZATION_STRING_SERIALIZATION_H_
