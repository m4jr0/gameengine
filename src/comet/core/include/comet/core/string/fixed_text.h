// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_STRING_FIXED_TEXT_H_
#define COMET_CORE_STRING_FIXED_TEXT_H_

#include "comet/core/primitive.h"
#include "comet/core/string/unicode.h"

namespace comet {
// Length and capacity count code units, excluding the trailing null.
template <typename Char, usize MaxLength>
struct BasicFixedText {
  static_assert(is_same_v<Char, schar> || is_same_v<Char, wchar>);
  static_assert(MaxLength < kUSizeMax);

  Char data[MaxLength + 1]{};
  usize length{0};

  [[nodiscard]] constexpr usize GetLength() const noexcept { return length; }

  [[nodiscard]] unicode::TextMetrics MeasureText() const noexcept {
    if (length > MaxLength) return {kInvalidSize, kInvalidSize};
    return unicode::MeasureText(data, length);
  }

  // A truncated assignment keeps the prefix and reports the loss.
  [[nodiscard]] constexpr bool Assign(
      const Char* source, usize count) noexcept {
    if (source == nullptr && count != 0) return false;

    length = count < MaxLength ? count : MaxLength;

    for (usize i{0}; i < length; ++i) data[i] = source[i];

    data[length] = Char{};
    return length == count;
  }
};

template <usize N>
using FixedText = BasicFixedText<schar, N>;
template <usize N>
using FixedWText = BasicFixedText<wchar, N>;
template <usize N>
using FixedTText = BasicFixedText<tchar, N>;
}  // namespace comet

#endif  // COMET_CORE_STRING_FIXED_TEXT_H_
