// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_ENGINE_ENGINE_CLIENT_H_
#define COMET_ENGINE_ENGINE_CLIENT_H_

#include "comet/core/essentials.h"

namespace comet {
// Run callbacks on the engine's scheduler fiber, not on a specific OS thread.
class EngineClient {
 public:
  EngineClient() = default;
  EngineClient(const EngineClient&) = delete;
  EngineClient(EngineClient&&) = delete;
  EngineClient& operator=(const EngineClient&) = delete;
  EngineClient& operator=(EngineClient&&) = delete;
  virtual ~EngineClient() = default;

  // Initialize the app after the runtime services are ready.
  virtual void OnInitialize() {}

  // Update once per frame before building the frame packets; use seconds.
  virtual void OnUpdate([[maybe_unused]] f64 delta_time) {}

  // Runs in the logic job after scene fences advance and before simulation.
  // Use this callback for scene and ECS writes that need a live logic packet.
  virtual void OnLogicUpdate([[maybe_unused]] f64 delta_time) {}

  // Finish client jobs and release resources before the scheduler stops.
  // Allow for incomplete initialization if OnInitialize throws.
  virtual void OnShutdown() {}
};
}  // namespace comet

#endif  // COMET_ENGINE_ENGINE_CLIENT_H_
