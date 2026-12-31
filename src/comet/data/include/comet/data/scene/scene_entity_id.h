// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_SCENE_SCENE_ENTITY_ID_H_
#define COMET_DATA_SCENE_SCENE_ENTITY_ID_H_

#include "comet/core/id/id128.h"
#include "comet/data/scene/scene_entity_id.generated.h"

namespace comet {
namespace scene {
inline constexpr SceneEntityId kInvalidSceneEntityId{};

[[nodiscard]] constexpr Id128 ToId128(SceneEntityId id) noexcept {
  return {
      .high = id.high,
      .low = id.low,
  };
}

[[nodiscard]] constexpr bool operator==(
    SceneEntityId lhs, SceneEntityId rhs) noexcept {
  return ToId128(lhs) == ToId128(rhs);
}

[[nodiscard]] constexpr bool IsValid(SceneEntityId id) noexcept {
  return id != kInvalidSceneEntityId;
}

[[nodiscard]] constexpr HashValue GenerateHash(SceneEntityId id) noexcept {
  return comet::GenerateHash(ToId128(id));
}

[[nodiscard]] inline bool TryParseSceneEntityId(
    const schar* text, usize length, SceneEntityId& id) noexcept {
  Id128 bits{};
  if (!TryParseId128(text, length, bits)) return false;

  const SceneEntityId parsed{bits.high, bits.low};
  if (!IsValid(parsed)) return false;
  id = parsed;
  return true;
}
}  // namespace scene

template <>
struct BufferFormatter<scene::SceneEntityId> {
  static usize Format(
      scene::SceneEntityId id, schar* buffer, usize capacity) noexcept {
    return FormatId128(scene::ToId128(id), buffer, capacity);
  }
};
}  // namespace comet

#endif  // COMET_DATA_SCENE_SCENE_ENTITY_ID_H_
