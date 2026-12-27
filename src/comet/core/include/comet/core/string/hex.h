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
template <typename T>
  requires(is_integral_v<T> && !is_signed_v<T> && !is_same_v<T, bool>)
[[nodiscard]] constexpr schar GetHexDigit(T value, usize index) noexcept {
  constexpr usize kDigitCount{sizeof(T) * kCharBit / kBitsPerHexDigit};

  if (index >= kDigitCount) return '\0';

  constexpr schar kDigits[]{"0123456789abcdef"};
  constexpr T kMask{(T{1} << kBitsPerHexDigit) - 1};

  const auto shift{kBitsPerHexDigit * (kDigitCount - 1 - index)};
  return kDigits[(value >> shift) & kMask];
}

// Accept either case and leave the destination unchanged on failure.
template <typename T>
  requires(is_integral_v<T> && !is_signed_v<T> && !is_same_v<T, bool>)
[[nodiscard]] constexpr bool TryParseHexDigit(schar c, T& value) noexcept {
  if (c >= '0' && c <= '9') {
    value = static_cast<T>(c - '0');
  } else if (c >= 'a' && c <= 'f') {
    value = static_cast<T>(c - 'a' + 10);
  } else if (c >= 'A' && c <= 'F') {
    value = static_cast<T>(c - 'A' + 10);
  } else {
    return false;
  }

  return true;
}
}  // namespace comet

#endif  // COMET_CORE_STRING_HEX_H_
