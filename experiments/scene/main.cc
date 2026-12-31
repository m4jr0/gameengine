// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <fstream>
#include <optional>
////////////////////////////////////////////////////////////////////////////////

#include "comet/engine/engine.h"
#include "live.h"
#include "sandbox.h"

#ifdef __linux__
#include "comet/platform/window/glfw/glfw_window.h"
#include "comet/render/render_manager.h"

// GLFW may be built with only Wayland support. Export a native ID only
// when both the linked library and the current session support X11.
extern "C" unsigned long glfwGetX11Window(GLFWwindow*) __attribute__((weak));
#endif  // __linux__

namespace comet {
namespace preview {
class Client final : public sandbox::Sandbox {
 public:
  void OnInitialize() override {
    std::ofstream{"live.phase"} << "Initializing Sandbox";
#ifdef __linux__
    if (glfwGetPlatform() == GLFW_PLATFORM_X11 && glfwGetX11Window) {
      auto* window{render::RenderManager::Get().GetWindowHandle()};
      std::ofstream{"live.x11"} << glfwGetX11Window(window);
    }
#endif  // __linux__
    Sandbox::OnInitialize();
    live_.emplace();
    std::ofstream{"live.phase"} << "Loading the Sandbox scene";
  }

  void OnLogicUpdate(f64 delta_time) override {
    Sandbox::OnLogicUpdate(delta_time);
    const auto state{scene::SceneManager::Get().GetSceneInstance().GetState()};
    if (state == scene::SceneInstanceState::Loading) return;
    if (state != scene::SceneInstanceState::Loaded || !live_->Tick()) {
      failed = true;
      engine->Quit();
    } else if (std::filesystem::exists("live.stop")) {
      engine->Quit();
    }
  }

  void OnShutdown() override {
    live_.reset();
    Sandbox::OnShutdown();
  }

  Engine* engine{nullptr};
  bool failed{false};

 private:
  std::optional<LiveScene> live_{};
};
}  // namespace preview
}  // namespace comet

int main() {
  std::ofstream{"live.phase"} << "Starting the engine and graphics driver";
  comet::preview::Client client{};
  comet::Engine engine{client};
  client.engine = &engine;
  engine.Run();
  return client.failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
