// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_SCENE_SCENE_ENTITY_ID_H_
#define COMET_DATA_SCENE_SCENE_ENTITY_ID_H_

#include "comet/core/essentials.h"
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
}  // namespace comet

#endif  // COMET_DATA_SCENE_SCENE_ENTITY_ID_H_
