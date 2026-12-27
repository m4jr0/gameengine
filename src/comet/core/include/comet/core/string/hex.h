// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_STRING_HEX_H_
#define COMET_CORE_STRING_HEX_H_

#include "comet/core/primitive.h"

namespace comet {
inline constexpr usize kBitsPerHexDigit{4};
inline constexpr usize kU64HexDigitCount{
    sizeof(u64) * kCharBit / kBitsPerHexDigit};

// Index from the most significant digit, including leading zeros.
[[nodiscard]] constexpr schar GetHexDigit(u64 value, usize index) noexcept {
  if (index >= kU64HexDigitCount) return '\0';
  constexpr schar kDigits[]{"0123456789abcdef"};
  constexpr u64 kMask{(u64{1} << kBitsPerHexDigit) - 1};
  const auto shift{kBitsPerHexDigit * (kU64HexDigitCount - 1 - index)};
  return kDigits[(value >> shift) & kMask];
}

[[nodiscard]] constexpr bool TryParseHexDigit(schar c, u8& value) noexcept {
  if (c >= '0' && c <= '9') {
    value = static_cast<u8>(c - '0');
  } else if (c >= 'a' && c <= 'f') {
    value = static_cast<u8>(c - 'a' + 10);
  } else if (c >= 'A' && c <= 'F') {
    value = static_cast<u8>(c - 'A' + 10);
  } else {
    return false;
  }
  return true;
}
}  // namespace comet

#endif  // COMET_CORE_STRING_HEX_H_
