// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_STRING_UNICODE_H_
#define COMET_CORE_STRING_UNICODE_H_

#include "comet/core/essentials.h"

namespace comet {
namespace unicode {
// Define scalar boundaries separately from byte layouts.
inline constexpr u32 kUtf8TwoByteCodeMin{0x80};
inline constexpr u32 kUtf8ContinuationPrefix{0x80};
inline constexpr u32 kUtf8TwoByteLeadMin{0xc2};
inline constexpr u32 kUtf8TwoByteLeadMax{0xdf};
inline constexpr u32 kUtf8ThreeByteLeadMin{0xe0};
inline constexpr u32 kUtf8ThreeByteLeadMax{0xef};
inline constexpr u32 kUtf8FourByteLeadMin{0xf0};
inline constexpr u32 kUtf8FourByteLeadMax{0xf4};
inline constexpr u32 kUtf8ThreeByteCodeMin{0x800};
inline constexpr u32 kSupplementaryMin{0x10000};
inline constexpr u32 kUtf8TwoBytePayloadMask{0x1f};
inline constexpr u32 kUtf8ThreeBytePayloadMask{0x0f};
inline constexpr u32 kUtf8FourBytePayloadMask{0x07};
inline constexpr u32 kUtf8ContinuationPrefixMask{0xc0};
inline constexpr u32 kUtf8TwoBytePrefix{0xc0};
inline constexpr u32 kUtf8ThreeBytePrefix{0xe0};
inline constexpr u32 kUtf8FourBytePrefix{0xf0};
inline constexpr u32 kUtf8ContinuationPayloadMask{0x3f};
inline constexpr u32 kUnicodeMax{0x10ffff};
inline constexpr u32 kHighSurrogateMin{0xd800};
inline constexpr u32 kHighSurrogateMax{0xdbff};
inline constexpr u32 kLowSurrogateMin{0xdc00};
inline constexpr u32 kLowSurrogateMax{0xdfff};
inline constexpr usize kUtf8PayloadBitCount{6};
inline constexpr usize kSurrogatePayloadBitCount{10};
inline constexpr u32 kSurrogatePayloadMask{0x3ff};

inline constexpr usize GetUtf8Size(u32 code) {
  if (code < kUtf8TwoByteCodeMin) return 1;
  if (code < kUtf8ThreeByteCodeMin) return 2;
  if (code < kSupplementaryMin) return 3;
  return 4;
}

// Decode one Unicode scalar value from a leading byte and continuation bytes.
// UTF-8 layouts: 0xxxxxxx, 110xxxxx, 1110xxxx, 11110xxx.
// Each continuation byte has the layout 10xxxxxx.

inline bool DecodeUtf8(const u8* data, usize size, usize& offset,
                       u32& code) {
  if (offset >= size) return false;
  const auto first{data[offset++]};
  if (first < kUtf8TwoByteCodeMin) {
    code = first;
    return true;
  }
  usize count{};
  u32 minimum{};
  if (first >= kUtf8TwoByteLeadMin && first <= kUtf8TwoByteLeadMax) {
    count = 1;
    minimum = kUtf8TwoByteCodeMin;
    code = first & kUtf8TwoBytePayloadMask;
  } else if (first >= kUtf8ThreeByteLeadMin && first <= kUtf8ThreeByteLeadMax) {
    count = 2;
    minimum = kUtf8ThreeByteCodeMin;
    code = first & kUtf8ThreeBytePayloadMask;
  } else if (first >= kUtf8FourByteLeadMin && first <= kUtf8FourByteLeadMax) {
    count = 3;
    minimum = kSupplementaryMin;
    code = first & kUtf8FourBytePayloadMask;
  } else {
    return false;
  }
  if (count > size - offset) return false;
  for (usize i{0}; i < count; ++i) {
    const auto byte{data[offset++]};
    if ((byte & kUtf8ContinuationPrefixMask) != kUtf8ContinuationPrefix) {
      return false;
    }
    // Append the six payload bits from the continuation byte.
    code = (code << kUtf8PayloadBitCount) | (byte & kUtf8ContinuationPayloadMask);
  }
  return code >= minimum && code <= kUnicodeMax &&
         !(code >= kHighSurrogateMin && code <= kLowSurrogateMax);
}

template <typename Char>
inline bool DecodeNative(const Char* data, usize length, usize& offset,
                         u32& code) {
  if (offset >= length) return false;
  if constexpr (sizeof(Char) == 1) {
    return DecodeUtf8(reinterpret_cast<const u8*>(data),
                      length, offset, code);
  } else {
    code = static_cast<u32>(data[offset++]);
    if constexpr (sizeof(Char) == 2) {
      if (code >= kHighSurrogateMin && code <= kHighSurrogateMax) {
        if (offset == length) return false;
        const auto low{static_cast<u32>(data[offset++])};
        if (low < kLowSurrogateMin || low > kLowSurrogateMax) return false;
        // Combine the ten payload bits from each UTF-16 surrogate.
        code = kSupplementaryMin +
               ((code - kHighSurrogateMin) << kSurrogatePayloadBitCount) +
               (low - kLowSurrogateMin);
      }
    }
    return code <= kUnicodeMax &&
           !(code >= kHighSurrogateMin && code <= kLowSurrogateMax);
  }
}

// Encode a validated Unicode scalar value into at most four bytes.
inline usize EncodeUtf8(u32 code, u8 (&bytes)[4]) {
  if (code < kUtf8TwoByteCodeMin) {
    bytes[0] = static_cast<u8>(code);
    return 1;
  }
  const auto count{GetUtf8Size(code)};
  for (usize i{count - 1}; i > 0; --i) {
    bytes[i] = static_cast<u8>(kUtf8ContinuationPrefix |
                               (code & kUtf8ContinuationPayloadMask));
    code >>= kUtf8PayloadBitCount;
  }
  const auto prefix{count == 2 ? kUtf8TwoBytePrefix
                    : count == 3 ? kUtf8ThreeBytePrefix
                                 : kUtf8FourBytePrefix};
  bytes[0] = static_cast<u8>(prefix | code);
  return count;
}
}  // namespace unicode
}  // namespace comet

#endif  // COMET_CORE_STRING_UNICODE_H_
