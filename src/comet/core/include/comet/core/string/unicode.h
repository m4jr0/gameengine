// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_STRING_UNICODE_H_
#define COMET_CORE_STRING_UNICODE_H_

#include "comet/core/essentials.h"

namespace comet {
namespace unicode {
// UTF-8 stores Unicode scalar values in one to four bytes.
// Each x is a payload bit. Fixed bits identify the byte's role.
// U+0000..U+007F:          0xxxxxxx
// U+0080..U+07FF:          110xxxxx 10xxxxxx
// U+0800..U+FFFF:          1110xxxx 10xxxxxx 10xxxxxx
// U+10000..U+10FFFF:       11110xxx 10xxxxxx 10xxxxxx 10xxxxxx
// Exclude U+D800..U+DFFF:  UTF-16 reserves these for surrogate pairs.
inline constexpr usize kUtf8MaxByteCount{4};

// Identify the first scalars requiring two, three and four UTF-8 bytes.
inline constexpr u32 kUtf8TwoByteCodeMin{0x80};     // U+0080.
inline constexpr u32 kUtf8ThreeByteCodeMin{0x800};  // U+0800.
inline constexpr u32 kSupplementaryMin{0x10000};    // U+10000.

// Bound leading bytes by their layout and valid scalar range.
// Reject C0/C1 (overlong encodings) and F5..FF (invalid leading bytes).
// Validate the complete scalar after decoding its continuation bytes.
inline constexpr u32 kUtf8TwoByteLeadMin{0xc2};  // 11000010 (110xxxxx).
inline constexpr u32 kUtf8TwoByteLeadMax{0xdf};  // 11011111.

inline constexpr u32 kUtf8ThreeByteLeadMin{0xe0};  // 11100000 (1110xxxx).
inline constexpr u32 kUtf8ThreeByteLeadMax{0xef};  // 11101111.

inline constexpr u32 kUtf8FourByteLeadMin{0xf0};  // 11110000 (11110xxx).
inline constexpr u32 kUtf8FourByteLeadMax{0xf4};  // 11110100.

// Keep only the x bits of each leading byte.
inline constexpr u32 kUtf8TwoBytePayloadMask{0x1f};    // 00011111.
inline constexpr u32 kUtf8ThreeBytePayloadMask{0x0f};  // 00001111.
inline constexpr u32 kUtf8FourBytePayloadMask{0x07};   // 00000111.

// Set the fixed leading bits, leaving the x bits clear.
inline constexpr u32 kUtf8TwoBytePrefix{0xc0};    // 11000000.
inline constexpr u32 kUtf8ThreeBytePrefix{0xe0};  // 11100000.
inline constexpr u32 kUtf8FourBytePrefix{0xf0};   // 11110000.

// Identify and encode continuation bytes (10xxxxxx).
inline constexpr u32 kUtf8ContinuationPrefixMask{0xc0};   // 11000000.
inline constexpr u32 kUtf8ContinuationPrefix{0x80};       // 10000000.
inline constexpr u32 kUtf8ContinuationPayloadMask{0x3f};  // 00111111.
inline constexpr usize kUtf8PayloadBitCount{6};

// Bound Unicode scalars and reserved UTF-16 surrogate code units.
inline constexpr u32 kUnicodeMax{0x10ffff};      // U+10FFFF.
inline constexpr u32 kHighSurrogateMin{0xd800};  // 1101100000000000.
inline constexpr u32 kHighSurrogateMax{0xdbff};  // 1101101111111111.
inline constexpr u32 kLowSurrogateMin{0xdc00};   // 1101110000000000.
inline constexpr u32 kLowSurrogateMax{0xdfff};   // 1101111111111111.

// Represent supplementary Unicode scalars (U+10000..U+10FFFF)
// in UTF-16 using a pair of 16-bit surrogate code units.
// Each surrogate carries ten payload bits:
// High surrogate:    110110xxxxxxxxxx (upper ten bits).
// Low surrogate:     110111xxxxxxxxxx (lower ten bits).
// Reserve U+D800..U+DFFF exclusively for this mechanism.
// Surrogates are not valid Unicode scalar values.
inline constexpr usize kSurrogatePayloadBitCount{10};
inline constexpr u32 kSurrogatePayloadMask{0x3ff};  // 0000001111111111.

constexpr usize GetUtf8Size(u32 code) {
  if (code < kUtf8TwoByteCodeMin) return 1;
  if (code < kUtf8ThreeByteCodeMin) return 2;
  if (code < kSupplementaryMin) return 3;
  return 4;
}

// Decode one Unicode scalar value from a leading byte and continuation bytes.
// UTF-8 layouts: 0xxxxxxx, 110xxxxx, 1110xxxx, 11110xxx.
// Each continuation byte has the layout 10xxxxxx.
inline bool DecodeUtf8(const u8* data, usize size, usize& offset, u32& code) {
  if (offset >= size) return false;

  const auto first{data[offset++]};
  if (first < kUtf8TwoByteCodeMin) {
    code = first;
    return true;
  }

  usize count{kInvalidSize};
  u32 minimum{kU32Max};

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

  COMET_ASSERT(count != kInvalidSize && minimum != kU32Max, "DecodeUtf8",
               "uninitialized UTF-8 sequence parameters");

  if (count > size - offset) return false;

  for (usize i{0}; i < count; ++i) {
    const auto byte{data[offset++]};

    if ((byte & kUtf8ContinuationPrefixMask) != kUtf8ContinuationPrefix) {
      return false;
    }

    // Append the six payload bits from the continuation byte.
    code =
        (code << kUtf8PayloadBitCount) | (byte & kUtf8ContinuationPayloadMask);
  }

  return code >= minimum && code <= kUnicodeMax &&
         !(code >= kHighSurrogateMin && code <= kLowSurrogateMax);
}

template <typename Char>
bool DecodeNative(const Char* data, usize length, usize& offset, u32& code) {
  if (offset >= length) return false;

  // Treat narrow code units as UTF-8 bytes.
  if constexpr (sizeof(Char) == 1) {
    return DecodeUtf8(reinterpret_cast<const u8*>(data), length, offset, code);
  } else {
    // Read a UTF-16 or UTF-32 code unit as an integer.
    code = static_cast<u32>(data[offset++]);

    if constexpr (sizeof(Char) == 2) {
      // UTF-16 represents supplementary scalars with two code units:
      // 110110xxxxxxxxxx (high), 110111xxxxxxxxxx (low).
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

    // Reject unpaired surrogates and values outside Unicode.
    return code <= kUnicodeMax &&
           !(code >= kHighSurrogateMin && code <= kLowSurrogateMax);
  }
}

// Count Unicode scalar values and their encoded UTF-8 bytes together.
// Neither count includes a trailing terminator.
struct TextMetrics {
  usize length{0};
  usize bytes{0};

  [[nodiscard]] constexpr bool IsValid() const noexcept {
    return length != kInvalidSize && bytes != kInvalidSize;
  }
};

template <typename Char>
[[nodiscard]] TextMetrics MeasureText(const Char* data, usize length) noexcept {
  if (!data && length != 0) return {kInvalidSize, kInvalidSize};

  TextMetrics result{};
  for (usize offset{0}; offset < length;) {
    u32 code{0};
    if (!DecodeNative(data, length, offset, code)) {
      return {kInvalidSize, kInvalidSize};
    }

    ++result.length;
    if constexpr (sizeof(Char) != 1) {
      const auto bytes{GetUtf8Size(code)};
      if (bytes >= kInvalidSize - result.bytes) return {0, kInvalidSize};
      result.bytes += bytes;
    }
  }

  if constexpr (sizeof(Char) == 1) result.bytes = length;
  return result;
}

// Count the native wide code units needed for a validated scalar.
constexpr usize GetWideLength(u32 code) {
  if constexpr (sizeof(wchar) == 2) {
    return code >= kSupplementaryMin ? 2 : 1;
  } else {
    return 1;
  }
}

// Encode a validated scalar into one UTF-32 or one or two UTF-16 code units.
inline usize EncodeWide(u32 code, wchar* output) {
  COMET_ASSERT(code <= kUnicodeMax &&
                   !(code >= kHighSurrogateMin && code <= kLowSurrogateMax),
               "EncodeWide", "invalid unicode scalar");

  if constexpr (sizeof(wchar) == 2) {
    if (GetWideLength(code) == 2) {
      code -= kSupplementaryMin;

      output[0] = static_cast<wchar>(kHighSurrogateMin +
                                     (code >> kSurrogatePayloadBitCount));
      output[1] =
          static_cast<wchar>(kLowSurrogateMin + (code & kSurrogatePayloadMask));
      return 2;
    }
  }

  output[0] = static_cast<wchar>(code);
  return 1;
}

// Encode a validated Unicode scalar value into at most four bytes.
inline usize EncodeUtf8(u32 code, u8 (&bytes)[kUtf8MaxByteCount]) {
  COMET_ASSERT(code <= kUnicodeMax &&
                   !(code >= kHighSurrogateMin && code <= kLowSurrogateMax),
               "EncodeUtf8", "invalid unicode scalar");

  // Store ASCII directly: its high bit is already zero.
  if (code < kUtf8TwoByteCodeMin) {
    bytes[0] = static_cast<u8>(code);
    return 1;
  }

  const auto count{GetUtf8Size(code)};
  COMET_ASSERT(count > 1 && count <= kUtf8MaxByteCount, "EncodeUtf8",
               "invalid multibyte sequence length");

  // Fill continuation bytes backwards, taking six low payload bits
  // at a time and adding the fixed 10 prefix.
  for (usize i{count - 1}; i > 0; --i) {
    bytes[i] = static_cast<u8>(kUtf8ContinuationPrefix |
                               (code & kUtf8ContinuationPayloadMask));
    // Discard the bits already stored in the continuation byte.
    code >>= kUtf8PayloadBitCount;
  }

  // Combine the remaining high payload bits with the leading prefix.
  const auto prefix{count == 2   ? kUtf8TwoBytePrefix
                    : count == 3 ? kUtf8ThreeBytePrefix
                                 : kUtf8FourBytePrefix};

  bytes[0] = static_cast<u8>(prefix | code);
  return count;
}
}  // namespace unicode
}  // namespace comet

#endif  // COMET_CORE_STRING_UNICODE_H_
