// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_ENGINE_ENGINE_H_
#define COMET_ENGINE_ENGINE_H_

#include "comet/core/essentials.h"
#include "comet/core/job/job.h"
#include "comet/engine/threading/engine_scheduler.h"
#include "comet/platform/input/glfw_input_backend.h"
#include "comet/runtime/event/event.h"
#include "comet/runtime/event/event_manager.h"
#include "comet/runtime/memory/allocator/tagged_allocator.h"
#include "comet/runtime/memory/memory_tag.h"

namespace comet {
class EngineClient;

class Engine final {
 public:
  // Keep the client alive for the lifetime of the engine.
  explicit Engine(EngineClient& client);
  Engine(const Engine&) = delete;
  Engine(Engine&&) = delete;
  Engine& operator=(const Engine&) = delete;
  Engine& operator=(Engine&&) = delete;
  ~Engine();

  void Run();
  void Quit();

  [[nodiscard]] bool IsRunning() const noexcept;
  [[nodiscard]] bool IsInitialized() const noexcept;

 private:
  void Initialize();
  void RunLoop();
  void ShutdownClient();
  void Update(f64& lag);
  void Stop();
  void Shutdown();

  // Not accessible to prevent some spaghetti code.
  inline static Engine* engine_{nullptr};
  static void OnSchedulerStarted(job::JobParamsHandle handle);
  void InitializeSchedulerBootstrap();

  void Exit();

  static Engine& Get();

  void OnEvent(const event::Event& event);

  void RegisterEvents();
  void UnregisterEvents();

  void RegisterSignalHandlers();

  void PreLoad();
  void Load();
  void PostLoad();
  void InitializeInput();

  void PrepareShutdown();
  void PreUnload();
  void Unload();
  void PostUnload();

  bool is_initialized_{false};
  bool is_running_{false};
  bool is_exit_requested_{false};

  EngineClient& client_;

  event::EventListenerId window_resize_listener_id_{
      event::kInvalidEventListenerId};
  event::EventListenerId window_close_listener_id_{
      event::kInvalidEventListenerId};

  engine::EngineScheduler scheduler_{};

  input::GlfwInputBackend glfw_input_backend_{};

  memory::TaggedSystemAllocator core_default_allocator_{
      memory::kEngineMemoryTagCore};

#ifdef COMET_LABELIZE_STRING_IDS
  memory::TaggedSystemAllocator string_id_label_allocator_{
      memory::kEngineMemoryTagStringId};
#endif  // COMET_LABELIZE_STRING_IDS
};
}  // namespace comet

#endif  // COMET_ENGINE_ENGINE_H_
