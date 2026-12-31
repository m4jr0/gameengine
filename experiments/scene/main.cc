// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <optional>
////////////////////////////////////////////////////////////////////////////////

#include "comet/engine/engine.h"
#include "live.h"
#include "sandbox.h"

namespace comet {
namespace preview {
class Client final : public sandbox::Sandbox {
 public:
  void OnInitialize() override {
    Sandbox::OnInitialize();
    live_.emplace();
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
  comet::preview::Client client{};
  comet::Engine engine{client};
  client.engine = &engine;
  engine.Run();
  return client.failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
