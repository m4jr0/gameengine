// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/scene/scene_manager.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/runtime/event/event_manager.h"
#include "comet/runtime/profiler/profiler.h"
#include "comet/runtime/scene/scene_event.h"

namespace comet {
namespace scene {
SceneManager& SceneManager::Get() {
  static SceneManager singleton{};
  return singleton;
}

void SceneManager::Update() {
  COMET_PROFILE("SceneManager::Update");
  const auto previous{instance_.GetState()};
  instance_.Update();

  if (previous == SceneInstanceState::Loading &&
      instance_.GetState() == SceneInstanceState::Loaded) {
    event::EventManager::Get().FireEvent<SceneLoadedEvent>();
  } else if (previous == SceneInstanceState::Unloading &&
             instance_.GetState() == SceneInstanceState::Empty) {
    memory_context_.Clear();
  }
}

bool SceneManager::LoadSceneResource(CTStringView asset_path) {
  if (asset_path.IsEmpty()) return false;
  return LoadSceneResource(
      resource::GenerateResourceIdFromPath<resource::SceneResource>(asset_path));
}

bool SceneManager::LoadSceneResource(resource::SceneResourceId id) {
  return IsRunning() && instance_.Instantiate(id, &components_);
}

bool SceneManager::UnloadSceneResource() {
  return IsRunning() && instance_.Unload();
}

void SceneManager::OnInitialize() { memory_context_.Initialize(); }

void SceneManager::OnShutdown() {
  instance_.ResetForShutdown();
  components_.Clear();
  memory_context_.Destroy();
}
}  // namespace scene
}  // namespace comet
