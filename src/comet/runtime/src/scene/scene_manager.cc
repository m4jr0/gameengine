// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/scene/scene_manager.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/job/job_utils.h"
#include "comet/core/job/scheduler.h"
#include "comet/runtime/event/event_manager.h"
#include "comet/runtime/profiler/profiler.h"
#include "comet/runtime/scene/scene_event.h"
#include "scene_preparation.h"

namespace comet {
namespace scene {
namespace internal {
struct SceneLoadRequest {
  memory::Allocator& storage;
  const SceneComponentRegistry& components;
  resource::SceneResourceId id;
  job::CounterGuard completion{};
  std::atomic_bool cancelled{false};
  PreparedScene* prepared{nullptr};
  bool ready{false};

  static void Run(job::JobParamsHandle params) {
    auto& load{*static_cast<SceneLoadRequest*>(params)};
    if (load.cancelled.load()) return;

    load.prepared = memory::Populate<PreparedScene>(
        load.storage.AllocateOne<PreparedScene>(), load.storage, load.id);
    load.ready = load.prepared->Prepare(&load.components, &load.cancelled);
  }
};
}  // namespace internal

SceneManager& SceneManager::Get() {
  static SceneManager singleton{};
  return singleton;
}

void SceneManager::Update() {
  COMET_PROFILE("SceneManager::Update");
  if (busy_) return;
  if (request_) {
    if (request_->completion.GetCounter()->IsZero()) FinishPreparation();
    return;
  }

  const auto previous{instance_.GetState()};
  instance_.Update();

  if (previous == SceneInstanceState::Loading &&
      instance_.GetState() == SceneInstanceState::Loaded) {
    if (load_state_ == SceneLoadState::Publishing) {
      load_state_ = SceneLoadState::Loaded;
    }
    event::EventManager::Get().FireEvent<SceneLoadedEvent>();
  } else if (previous == SceneInstanceState::Unloading &&
             instance_.GetState() == SceneInstanceState::Empty) {
    memory_context_.Clear();
    if (load_state_ == SceneLoadState::Cancelling) {
      load_state_ = SceneLoadState::Cancelled;
    } else if (load_state_ == SceneLoadState::Publishing) {
      // A partial attachment has now finished rolling back.
      load_state_ = SceneLoadState::Failed;
    }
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
  load_state_ = SceneLoadState::Invalid;
  const auto loaded{instance_.Instantiate(id, &components_)};
  busy_ = false;
  return loaded;
}

bool SceneManager::UnloadSceneResource() {
  if (!IsRunning() || !instance_.Unload()) return false;
  load_state_ = SceneLoadState::Invalid;
  return true;
}

SceneLoadTicket SceneManager::LoadSceneAsync(CTStringView asset_path) {
  if (asset_path.IsEmpty()) return {};
  return LoadSceneAsync(
      resource::GenerateResourceIdFromPath<resource::SceneResource>(asset_path));
}

SceneLoadTicket SceneManager::LoadSceneAsync(resource::SceneResourceId id) {
  auto& scheduler{job::Scheduler::Get()};
  if (!CanBeginLoad() || !id || !resource::ResourceManager::Get().IsRunning() ||
      scheduler.GetFiberWorkerCount() == 0) {
    return {};
  }

  auto& storage{memory_context_.GetPreparationAllocator()};
  using Request = internal::SceneLoadRequest;
  request_ = memory::Populate<Request>(storage.AllocateOne<Request>(), storage,
                                       components_, id);
  if (++ticket_.generation == 0) ++ticket_.generation;
  load_state_ = SceneLoadState::Preparing;
  scheduler.Kick(job::GenerateJobDescr(
      job::JobPriority::Normal, Request::Run, request_, job::JobStackSize::Large,
      request_->completion.GetCounter(), "scene_prepare"));
  return ticket_;
}

SceneLoadState SceneManager::GetLoadState(SceneLoadTicket ticket) const {
  if (!ticket || ticket.generation != ticket_.generation) {
    return SceneLoadState::Invalid;
  }
  return load_state_;
}

bool SceneManager::CancelSceneLoad(SceneLoadTicket ticket) {
  if (busy_) return false;
  switch (GetLoadState(ticket)) {
    case SceneLoadState::Preparing:
      request_->cancelled.store(true);
      break;
    case SceneLoadState::Publishing:
      if (instance_.rollback_) return false;
      instance_.rollback_ = true;
      break;
    default:
      return false;
  }
  load_state_ = SceneLoadState::Cancelling;
  return true;
}

void SceneManager::FinishPreparation() {
  // The job counter publishes both the result and all nested dependency
  // writes. Only the logic fiber releases the request and its arena.
  const auto ready{request_->ready};
  prepared_ = request_->prepared;
  request_->~SceneLoadRequest();
  request_ = nullptr;

  if (load_state_ == SceneLoadState::Cancelling) {
    load_state_ = SceneLoadState::Cancelled;
  } else if (ready && instance_.CanInstantiate()) {
    load_state_ = SceneLoadState::Publishing;
    if (PublishPreparedScene() ||
        instance_.GetState() == SceneInstanceState::Loading) {
      return;
    }
    load_state_ = SceneLoadState::Failed;
    return;
  } else {
    load_state_ = SceneLoadState::Failed;
  }

  if (prepared_) {
    DiscardPreparedScene();
  } else {
    memory_context_.ClearPreparation();
  }
}

void SceneManager::DrainPreparation() {
  if (request_) {
    (void)CancelSceneLoad(ticket_);
    request_->completion.Wait();
    FinishPreparation();
  }
  DiscardPreparedScene();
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
  load_state_ = SceneLoadState::Invalid;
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

void SceneManager::OnPrepareShutdown() { DrainPreparation(); }

void SceneManager::OnInitialize() { memory_context_.Initialize(); }

void SceneManager::OnShutdown() {
  DrainPreparation();
  load_state_ = SceneLoadState::Invalid;
  instance_.ResetForShutdown();
  components_.Clear();
  memory_context_.Destroy();
}
}  // namespace scene
}  // namespace comet
