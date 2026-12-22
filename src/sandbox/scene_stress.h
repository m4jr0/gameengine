// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_SANDBOX_SCENE_STRESS_H_
#define COMET_SANDBOX_SCENE_STRESS_H_

#include "comet/core/container/array.h"
#include "comet/runtime/entity/entity_changes_fence.h"
#include "comet/runtime/entity/entity_id.h"

namespace comet {
namespace sandbox {
// Optional Sandbox workloads. None of these entities belong to the scene asset.
class SceneStress {
 public:
  void Update(f64 delta_time);
  void Clear();

 private:
  void SpawnGrid();
  void PositionGrid();
  void DestroyGrid();

  static constexpr usize kGridWidth_{4};
  static constexpr usize kGridHeight_{4};
  StaticArray<entity::EntityId, kGridWidth_ * kGridHeight_> grid_{};
  entity::EntityChangesFence fence_{};
  f64 timer_{0.0};
  bool spawned_{false};
};
}  // namespace sandbox
}  // namespace comet

#endif  // COMET_SANDBOX_SCENE_STRESS_H_
