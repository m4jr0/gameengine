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
#include "scene_preparation.h"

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
  if (!CanBeginLoad()) return false;
  busy_ = true;
  const auto loaded{instance_.Instantiate(id, &components_)};
  busy_ = false;
  return loaded;
}

bool SceneManager::UnloadSceneResource() {
  return IsRunning() && instance_.Unload();
}

bool SceneManager::PrepareSceneResource(CTStringView asset_path) {
  if (asset_path.IsEmpty()) return false;
  return PrepareSceneResource(
      resource::GenerateResourceIdFromPath<resource::SceneResource>(asset_path));
}

bool SceneManager::PrepareSceneResource(resource::SceneResourceId id) {
  if (!CanBeginLoad() || !id || !resource::ResourceManager::Get().IsRunning()) {
    return false;
  }

  busy_ = true;
  auto& storage{memory_context_.GetPreparationAllocator()};
  prepared_ = memory::Populate<internal::PreparedScene>(
      storage.AllocateOne<internal::PreparedScene>(), storage, id);
  const auto ready{prepared_->Prepare(&components_)};
  busy_ = false;
  if (ready) return true;

  DiscardPreparedScene();
  return false;
}

bool SceneManager::PublishPreparedScene() {
  if (!IsRunning() || !HasPreparedScene() || !instance_.CanInstantiate()) {
    return false;
  }

  busy_ = true;
  const auto published{instance_.Publish(*prepared_)};
  busy_ = false;
  DiscardPreparedScene();
  return published;
}

void SceneManager::DiscardPreparedScene() {
  if (!HasPreparedScene()) return;
  busy_ = true;
  prepared_->~PreparedScene();
  prepared_ = nullptr;
  memory_context_.ClearPreparation();
  busy_ = false;
}

void SceneManager::OnPrepareShutdown() { DiscardPreparedScene(); }

void SceneManager::OnInitialize() { memory_context_.Initialize(); }

void SceneManager::OnShutdown() {
  DiscardPreparedScene();
  instance_.ResetForShutdown();
  components_.Clear();
  memory_context_.Destroy();
}
}  // namespace scene
}  // namespace comet
