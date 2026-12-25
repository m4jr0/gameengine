// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_SANDBOX_SANDBOX_H_
#define COMET_SANDBOX_SANDBOX_H_

#include "camera_handler.h"
#include "comet/core/essentials.h"
#include "comet/engine/engine_client.h"
#include "scene_stress.h"

namespace comet {
namespace sandbox {
class Sandbox : public EngineClient {
 public:
  Sandbox() = default;
  Sandbox(const Sandbox&) = delete;
  Sandbox(Sandbox&&) = delete;
  Sandbox& operator=(const Sandbox&) = delete;
  Sandbox& operator=(Sandbox&&) = delete;
  ~Sandbox() override = default;

  void OnInitialize() override;
  void OnUpdate(f64 delta_time) override;
  void OnLogicUpdate(f64 delta_time) override;
  void OnShutdown() override;

 private:
  enum class SceneState : u8 { Pending, Loading, Active, Inactive };

  void OnSceneReady();
  void ResetSceneSettings();

  CameraHandler camera_handler_{};
  SceneStress stress_{};
  f32 previous_azimuth_{.0f};
  SceneState scene_state_{SceneState::Inactive};
};
}  // namespace sandbox
}  // namespace comet

#endif  // COMET_SANDBOX_SANDBOX_H_
