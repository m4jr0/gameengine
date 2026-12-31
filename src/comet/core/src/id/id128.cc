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
#include "comet/core/string/hex.h"

namespace comet {
namespace {
constexpr bool IsSeparator(usize offset) noexcept {
  return offset == 8 || offset == 13 || offset == 18 || offset == 23;
}
}  // namespace

bool TryParseId128(const schar* text, usize length, Id128& id) noexcept {
  if (text == nullptr || length != kId128StringLength) return false;

  Id128 decoded{};
  usize digit{0};

  for (usize offset{0}; offset < length; ++offset) {
    const auto c{text[offset]};
    if (IsSeparator(offset)) {
      if (c != '-') return false;
      continue;
    }

    u8 value{0};
    if (!TryParseHexDigit(c, value)) return false;

    auto& half{digit < kU64HexDigitCount ? decoded.high : decoded.low};
    half = (half << kBitsPerHexDigit) | value;
    ++digit;
  }

  id = decoded;
  return true;
}

usize FormatId128(Id128 id, schar* buffer, usize capacity) noexcept {
  if (buffer == nullptr || capacity == 0) return 0;

  const auto length{math::Min(capacity - 1, kId128StringLength)};
  usize digit{0};

  for (usize offset{0}; offset < length; ++offset) {
    if (IsSeparator(offset)) {
      buffer[offset] = '-';
      continue;
    }

    const auto half{digit < kU64HexDigitCount ? id.high : id.low};
    buffer[offset] = GetHexDigit(half, digit % kU64HexDigitCount);
    ++digit;
  }

  buffer[length] = '\0';
  return length;
}
}  // namespace comet
