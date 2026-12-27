// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_ID_ID128_H_
#define COMET_CORE_ID_ID128_H_

#include "comet/core/essentials.h"
#include "comet/core/format/buffer_formatter.h"
#include "comet/core/hash/hash.h"

namespace comet {
// Raw bits in display order. Each domain defines its own invalid values.
struct Id128 {
  u64 high{0};
  u64 low{0};

  constexpr bool operator==(const Id128&) const noexcept = default;
};

[[nodiscard]] constexpr HashValue GenerateHash(Id128 id) noexcept {
  return HashCombine(id.high, id.low);
}

inline constexpr usize kId128StringLength{36};
inline constexpr usize kId128BufferLength{kId128StringLength + 1};

// Accept exactly 8-4-4-4-12 hexadecimal digits in either case. The input
// need not be terminated. Failure leaves the destination unchanged.
[[nodiscard]] bool TryParseId128(
    const schar* text, usize length, Id128& id) noexcept;

// Write lowercase text and return the characters written, excluding the
// terminator. A short buffer receives a terminated prefix if capacity permits.
[[nodiscard]] usize FormatId128(
    Id128 id, schar* buffer, usize capacity) noexcept;

template <>
struct BufferFormatter<Id128> {
  static usize Format(Id128 id, schar* buffer, usize capacity) noexcept {
    return FormatId128(id, buffer, capacity);
  }
};
}  // namespace comet

#endif  // COMET_CORE_ID_ID128_H_
