// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/entity/factory/entity_factory_manager.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/runtime/animation/animation_manager.h"
#include "comet/runtime/camera/camera_manager.h"
#include "comet/runtime/entity/component.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/geometry/geometry_manager.h"
#include "comet/runtime/light/light_manager.h"

namespace comet {
namespace entity {
namespace {
void ReleaseMesh(EntityId id, geometry::MeshComponent& mesh,
                 const geometry::MeshComponent* next, bool published) {
  if (!mesh.mesh_handle || (next && mesh.mesh_handle == next->mesh_handle))
    return;
  if (published) {
    auto& frames{frame::FrameManager::Get()};
    if (frames.IsRunning()) {
      if (auto* packet{frames.GetLogicFramePacket()})
        packet->RegisterRemovedGeometry(id, mesh.model_entity_id,
                                        mesh.mesh_handle);
    }
  }
  geometry::GeometryManager::Get().Destroy(mesh.mesh_handle);
}

template <typename T, auto Destroy>
void ReleaseResource(EntityId, T& value, const T* next, bool) {
  if (value.resource_handle &&
      (!next || next->resource_handle != value.resource_handle))
    (geometry::GeometryManager::Get().*Destroy)(&value);
}

void ReleaseAnimation(EntityId, animation::AnimationComponent& value,
                      const animation::AnimationComponent* next, bool) {
  if (value.clip_handle && (!next || next->clip_handle != value.clip_handle))
    animation::AnimationManager::Get().DestroyAnimationComponent(&value);
}

template <typename T, typename Manager>
void ReleaseObject(EntityId, T& value, const T* next, bool) {
  if (!value.handle || (next && next->handle == value.handle)) return;
  auto& manager{Manager::Get()};
  if (manager.IsAlive(value.handle)) manager.Destroy(value.handle);
}
}  // namespace

EntityFactoryManager& EntityFactoryManager::Get() {
  static EntityFactoryManager singleton{};
  return singleton;
}

const MeshHandler* EntityFactoryManager::GetMesh() const {
  return mesh_handler_.get();
}

const ModelHandler* EntityFactoryManager::GetModel() const {
  return model_handler_.get();
}

const PrimitiveHandler* EntityFactoryManager::GetPrimitive() const {
  return primitive_handler_.get();
}

void EntityFactoryManager::OnInitialize() {
  using namespace geometry;
  RegisterComponentCleanup<MeshComponent, ReleaseMesh,
                           &MeshComponent::mesh_handle>();
  RegisterComponentCleanup<StaticModelComponent,
      ReleaseResource<StaticModelComponent,
                      &GeometryManager::DestroyStaticModelComponent>,
      &StaticModelComponent::resource_handle>();
  RegisterComponentCleanup<SkeletalModelComponent,
      ReleaseResource<SkeletalModelComponent,
                      &GeometryManager::DestroySkeletalModelComponent>,
      &SkeletalModelComponent::resource_handle>();
  RegisterComponentCleanup<SkeletonComponent,
      ReleaseResource<SkeletonComponent,
                      &GeometryManager::DestroySkeletonComponent>,
      &SkeletonComponent::resource_handle>();
  RegisterComponentCleanup<animation::AnimationComponent, ReleaseAnimation,
                           &animation::AnimationComponent::clip_handle>();
  RegisterComponentCleanup<camera::OwnedCameraComponent,
      ReleaseObject<camera::OwnedCameraComponent, camera::CameraManager>,
      &camera::OwnedCameraComponent::handle>();
  RegisterComponentCleanup<light::OwnedLightComponent,
      ReleaseObject<light::OwnedLightComponent, light::LightManager>,
      &light::OwnedLightComponent::handle>();

  primitive_handler_ = std::make_unique<PrimitiveHandler>();
  mesh_handler_ = std::make_unique<MeshHandler>();
  model_handler_ = std::make_unique<ModelHandler>();
  primitive_handler_->Initialize();
  mesh_handler_->Initialize();
  model_handler_->Initialize();
}

void EntityFactoryManager::OnShutdown() {
  model_handler_->Shutdown();
  mesh_handler_->Shutdown();
  primitive_handler_->Shutdown();
  model_handler_ = nullptr;
  mesh_handler_ = nullptr;
  primitive_handler_ = nullptr;
}
}  // namespace entity
}  // namespace comet
