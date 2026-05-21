// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_HASH_CRC32_H_
#define COMET_CORE_HASH_CRC32_H_

// External. ///////////////////////////////////////////////////////////////////
#include <array>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"

namespace comet {
namespace internal {
inline constexpr auto kCrc32Table{[]() constexpr {
  std::array<u32, 256> table{};

  for (u32 i{0}; i < table.size(); ++i) {
    u32 value{i};

    for (u32 bit{0}; bit < 8; ++bit) {
      value = (value >> 1) ^ ((value & 1u) != 0 ? 0xedb88320u : 0u);
    }

    table[i] = value;
  }

  return table;
}()};

template <typename Byte>
constexpr u32 HashCrc32Bytes(const Byte* data, usize length) {
  u32 crc{kU32Max};

  for (usize i{0}; i < length; ++i) {
    crc = kCrc32Table[(crc ^ static_cast<u8>(data[i])) & 0xffu] ^ (crc >> 8);
  }

  return crc ^ kU32Max;
}
}  // namespace internal
}  // namespace comet

#endif  // COMET_CORE_HASH_CRC32_H_
