// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_SCENE_SCENE_ENTITY_ID_H_
#define COMET_DATA_SCENE_SCENE_ENTITY_ID_H_

#include "comet/core/essentials.h"
#include "comet/core/format/buffer_formatter.h"
#include "comet/core/hash/hash.h"
#include "comet/data/scene/scene_entity_id.generated.h"

namespace comet {
namespace scene {
inline constexpr SceneEntityId kInvalidSceneEntityId{};

constexpr bool operator==(SceneEntityId lhs, SceneEntityId rhs) noexcept {
  return lhs.high == rhs.high && lhs.low == rhs.low;
}

constexpr bool IsValid(SceneEntityId id) noexcept {
  return id != kInvalidSceneEntityId;
}

constexpr HashValue GenerateHash(SceneEntityId id) noexcept {
  return HashCombine(id.high, id.low);
}
}  // namespace scene

// Use the same 8-4-4-4-12 spelling as the authored scene, including leading
// zeros.
template <>
struct BufferFormatter<scene::SceneEntityId> {
  static usize Format(scene::SceneEntityId id, schar* buffer, usize capacity) {
    if (!buffer || !capacity) return 0;

    constexpr schar kHex[]{"0123456789abcdef"};
    constexpr usize kDigitsPerHalf{16};
    usize offset{0};

    for (usize digit{0}; digit < 2 * kDigitsPerHalf; ++digit) {
      if (digit == 8 || digit == 12 || digit == 16 || digit == 20) {
        if (offset == capacity - 1) break;
        buffer[offset++] = '-';
      }

      if (offset == capacity - 1) break;

      const auto half{digit < kDigitsPerHalf ? id.high : id.low};
      const auto shift{4 * (kDigitsPerHalf - 1 - digit % kDigitsPerHalf)};
      buffer[offset++] = kHex[(half >> shift) & 0xf];
    }

    buffer[offset] = '\0';
    return offset;
  }
};
}  // namespace comet

#endif  // COMET_DATA_SCENE_SCENE_ENTITY_ID_H_
