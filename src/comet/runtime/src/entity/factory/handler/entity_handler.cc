// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/entity/factory/handler/entity_handler.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/runtime/entity/entity_changes_fence.h"
#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/geometry/component/mesh_component.h"
#include "comet/runtime/physics/physics_manager.h"

namespace comet {
namespace entity {
void AttachTransform(EntityId id, EntityId parent, EntityId root,
                     const math::Mat4& local, const math::Mat4& global) {
  auto& manager{EntityManager::Get()};
  auto& physics{physics::PhysicsManager::Get()};
  if (parent == kInvalidEntityId) {
    manager.AddComponents(
        id, physics.GenerateTransformComponent(id, parent, local, global),
        physics.GenerateTransformRootComponent());
  } else {
    manager.AddChildComponents(
        id, parent,
        physics.GenerateTransformComponent(root, parent, local, global));
  }
}

bool Handler::AttachMesh(EntityId id, geometry::MeshComponent mesh) {
  if (!mesh.mesh_handle) return false;
  EntityManager::Get().AddComponents(id, TransferComponent(mesh));
  AfterEntityChanges([id] {
    auto& manager{EntityManager::Get()};
    if (!manager.IsEntity(id)) return;
    const auto* component{manager.GetComponent<geometry::MeshComponent>(id)};
    if (!component) return;  // Removed before publication.
    const auto* transform{
        manager.GetComponent<transform::TransformComponent>(id)};
    auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
    COMET_ASSERT(transform && packet, "Handler::AttachMesh",
                 "missing transform or logic packet");
    if (transform && packet) packet->RegisterNewGeometry(id, component, transform);
  });
  return true;
}

Handler::~Handler() {
  COMET_ASSERT(!is_initialized_, "entity::Handler::~Handler",
               "handler is still initialized");
}

void Handler::Initialize() {
  COMET_ASSERT(!is_initialized_, "entity::Handler::Initialize",
               "handler is already initialized");
  OnInitialize();
  is_initialized_ = true;
}

void Handler::Shutdown() {
  COMET_ASSERT(is_initialized_, "entity::Handler::Shutdown",
               "handler is not initialized");
  OnShutdown();
  is_initialized_ = false;
}

bool Handler::IsInitialized() const noexcept { return is_initialized_; }

void Handler::OnInitialize() {}

void Handler::OnShutdown() {}
}  // namespace entity
}  // namespace comet
