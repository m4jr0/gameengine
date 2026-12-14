// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_STRING_SERIALIZATION_H_
#define COMET_CORE_SERIALIZATION_STRING_SERIALIZATION_H_

#include <utility>

#include "comet/core/serialization/serialization.h"
#include "comet/core/string/tstring.h"

namespace comet {
namespace serialization {
namespace string_detail {
inline bool DecodeUtf8(const u8* data, usize size, usize& offset,
                       u32& code) {
  if (offset >= size) return false;
  const auto first{data[offset++]};
  if (first < 0x80) {
    code = first;
    return true;
  }
  usize count{};
  u32 minimum{};
  if (first >= 0xc2 && first <= 0xdf) {
    count = 1;
    minimum = 0x80;
    code = first & 0x1f;
  } else if (first >= 0xe0 && first <= 0xef) {
    count = 2;
    minimum = 0x800;
    code = first & 0x0f;
  } else if (first >= 0xf0 && first <= 0xf4) {
    count = 3;
    minimum = 0x10000;
    code = first & 0x07;
  } else {
    return false;
  }
  if (count > size - offset) return false;
  for (usize i{0}; i < count; ++i) {
    const auto byte{data[offset++]};
    if ((byte & 0xc0) != 0x80) return false;
    code = (code << 6) | (byte & 0x3f);
  }
  return code >= minimum && code <= 0x10ffff &&
         !(code >= 0xd800 && code <= 0xdfff);
}

inline bool DecodeNative(const TString& value, usize& offset, u32& code) {
  if constexpr (sizeof(tchar) == 1) {
    return DecodeUtf8(reinterpret_cast<const u8*>(value.GetCTStr()),
                      value.GetLength(), offset, code);
  } else {
    code = static_cast<u32>(value[offset++]);
    if constexpr (sizeof(tchar) == 2) {
      if (code >= 0xd800 && code <= 0xdbff) {
        if (offset == value.GetLength()) return false;
        const auto low{static_cast<u32>(value[offset++])};
        if (low < 0xdc00 || low > 0xdfff) return false;
        code = 0x10000 + ((code - 0xd800) << 10) + low - 0xdc00;
      }
    }
    return code <= 0x10ffff && !(code >= 0xd800 && code <= 0xdfff);
  }
}

inline usize EncodeUtf8(u32 code, u8 (&bytes)[4]) {
  if (code < 0x80) {
    bytes[0] = static_cast<u8>(code);
    return 1;
  }
  const usize count{code < 0x800 ? 2u : code < 0x10000 ? 3u : 4u};
  for (usize i{count - 1}; i > 0; --i) {
    bytes[i] = static_cast<u8>(0x80 | (code & 0x3f));
    code >>= 6;
  }
  bytes[0] = static_cast<u8>((count == 2 ? 0xc0 : count == 3 ? 0xe0 : 0xf0) |
                             code);
  return count;
}
}  // namespace string_detail

template <>
struct SerializationTraits<TString> {
  template <typename A>
  static bool Write(A& archive, const TString& value) {
    usize length{};
    for (usize i{0}; i < value.GetLength();) {
      u32 code{};
      if (!string_detail::DecodeNative(value, i, code)) {
        return archive.Fail(ArchiveError::InvalidValue);
      }
      u8 bytes[4]{};
      const auto count{string_detail::EncodeUtf8(code, bytes)};
      if (count > std::numeric_limits<usize>::max() - length) {
        return archive.Fail(ArchiveError::Overflow);
      }
      length += count;
    }
    if (!Serialize(archive, static_cast<u64>(length))) return false;
    if constexpr (sizeof(tchar) == 1) {
      return archive.WriteBytes(value.GetCTStr(), length);
    } else {
      for (usize i{0}; i < value.GetLength();) {
        u32 code{};
        if (!string_detail::DecodeNative(value, i, code)) {
          return archive.Fail(ArchiveError::InvalidValue);
        }
        u8 bytes[4]{};
        const auto count{string_detail::EncodeUtf8(code, bytes)};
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
      if (!string_detail::DecodeUtf8(data, size, i, code)) {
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
        if (!string_detail::DecodeUtf8(data, size, i, code)) {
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
