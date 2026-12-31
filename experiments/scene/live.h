// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_EXPERIMENTS_SCENE_LIVE_H_
#define COMET_EXPERIMENTS_SCENE_LIVE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <filesystem>
#include <fstream>
#include <string>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/numeric_utils.h"
#include "comet/runtime/camera/camera_manager.h"
#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/scene/scene_manager.h"
#include "comet/runtime/transform/transform.h"

namespace comet {
namespace preview {
// The same local ID is safe in each independent instance.
inline constexpr scene::SceneEntityId kRoot{0, 1};
inline constexpr usize kMaxCopies{16};

class LiveScene {
 public:
  ~LiveScene() {
    for (auto& copy : copies_) copy.ResetForShutdown();
  }

  // Rust publishes complete, numbered commands in this session's private
  // directory. Wait for structural changes before processing the next one.
  bool Tick() {
    if (pending_) {
      auto& copy{copies_[pending_index_]};
      copy.Update();
      if (copy.GetState() == scene::SceneInstanceState::Loading ||
          copy.GetState() == scene::SceneInstanceState::Unloading) {
        return true;
      }
      pending_ = false;
      if (adding_ && !Position(pending_index_, position_)) return false;
    }

    if (!ready_) {
      if (!std::ofstream{"live.ready"}) return false;
      ready_ = true;
    }

    const auto path{"command-" + std::to_string(sequence_)};
    std::ifstream input{path};
    if (!input) return true;
    if (!Apply(input)) return false;
    input.close();
    ++sequence_;
    std::error_code error{};
    std::filesystem::remove(path, error);
    return true;
  }

  entity::EntityId Root(usize index) const {
    return copies_[index].GetEntity(kRoot);
  }

 private:
  bool Position(usize index, const math::Vec3& position) {
    auto& entities{entity::EntityManager::Get()};
    const auto id{Root(index)};
    if (!entities.IsEntity(id)) return false;
    auto* transform{entities.GetComponent<transform::TransformComponent>(id)};
    if (!transform) return false;
    auto local{transform->local};
    local[3] = math::Vec4{position, 1.0f};
    transform::SetLocalTransform(transform, local);
    return true;
  }

  bool Apply(std::istream& input) {
    std::string op{};
    usize index{0};
    math::Vec3 v{};
    if (!(input >> op >> index >> v.x >> v.y >> v.z) ||
        index >= kMaxCopies || !math::IsFinite(v.x) ||
        !math::IsFinite(v.y) || !math::IsFinite(v.z)) {
      return false;
    }
    auto& cameras{camera::CameraManager::Get()};
    const auto camera{cameras.GetMainCamera()};
    if (!cameras.IsAlive(camera)) return false;
    if (op == "move") {
      cameras.Move(camera, v);
    } else if (op == "look") {
      cameras.Rotate(camera, math::Vec2{v.x, v.y});
    } else if (op == "fov") {
      cameras.SetFov(camera, v.x);
    } else if (op == "reset") {
      cameras.Reset(camera);
    } else if (op == "position") {
      return Position(index, v);
    } else if (op == "spawn" || op == "remove") {
      adding_ = op == "spawn";
      pending_index_ = index;
      position_ = v;
      const auto id{resource::GenerateResourceIdFromPath<resource::SceneResource>(
          COMET_CTSTRING_VIEW("scenes/live_eve.cscene"))};
      pending_ = adding_ ? copies_[index].Instantiate(id)
                         : copies_[index].Unload();
      return pending_;
    } else {
      return false;
    }
    return true;
  }

  scene::SceneInstance copies_[kMaxCopies]{};
  math::Vec3 position_{};
  usize pending_index_{0};
  u64 sequence_{0};
  bool ready_{false};
  bool pending_{false};
  bool adding_{false};
};
}  // namespace preview
}  // namespace comet

#endif  // COMET_EXPERIMENTS_SCENE_LIVE_H_
