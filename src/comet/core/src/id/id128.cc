// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_core_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/core/id/id128.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/math_scalar.h"

namespace comet {
namespace {
constexpr usize kDigitsPerHalf{16};
constexpr usize kBitsPerDigit{4};

constexpr bool IsSeparator(usize offset) noexcept {
  return offset == 8 || offset == 13 || offset == 18 || offset == 23;
}
}  // namespace

bool TryParseId128(const schar* text, usize length, Id128& id) noexcept {
  if (!text || length != kId128StringLength) return false;

  Id128 decoded{};
  usize digit{0};
  for (usize offset{0}; offset < length; ++offset) {
    const auto c{text[offset]};
    if (IsSeparator(offset)) {
      if (c != '-') return false;
      continue;
    }

    u64 value{0};
    if (c >= '0' && c <= '9') {
      value = c - '0';
    } else if (c >= 'a' && c <= 'f') {
      value = c - 'a' + 10;
    } else if (c >= 'A' && c <= 'F') {
      value = c - 'A' + 10;
    } else {
      return false;
    }

    auto& half{digit < kDigitsPerHalf ? decoded.high : decoded.low};
    half = (half << kBitsPerDigit) | value;
    ++digit;
  }

  id = decoded;
  return true;
}

usize FormatId128(Id128 id, schar* buffer, usize capacity) noexcept {
  if (!buffer || !capacity) return 0;

  constexpr schar kHex[]{"0123456789abcdef"};
  const auto length{math::Min(capacity - 1, kId128StringLength)};
  usize digit{0};
  for (usize offset{0}; offset < length; ++offset) {
    if (IsSeparator(offset)) {
      buffer[offset] = '-';
      continue;
    }

    const auto half{digit < kDigitsPerHalf ? id.high : id.low};
    const auto shift{
        kBitsPerDigit * (kDigitsPerHalf - 1 - digit % kDigitsPerHalf)};
    buffer[offset] = kHex[(half >> shift) & 0xf];
    ++digit;
  }

  buffer[length] = '\0';
  return length;
}
}  // namespace comet
