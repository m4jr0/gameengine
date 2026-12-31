// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/entity/factory/handler/entity_model_handler.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/scratch_allocator.h"
#include "comet/runtime/animation/animation_manager.h"
#include "comet/runtime/animation/component/animation_component.h"
#include "comet/runtime/entity/entity_changes_fence.h"
#include "comet/runtime/entity/entity_event.h"
#include "comet/runtime/event/event_manager.h"
#include "comet/runtime/profiler/profiler.h"
#include "comet/runtime/resource/resource_manager.h"

namespace comet {
namespace entity {
namespace {
void RegisterModelGeometry(EntityId model_id) {
  auto& manager{EntityManager::Get()};
  auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
  if (!manager.IsEntity(model_id)) return;
  const auto* model_transform{
      manager.GetComponent<transform::TransformComponent>(model_id)};
  COMET_ASSERT(model_transform != nullptr && packet != nullptr,
               "RegisterModelGeometry", "missing transform or packet");
  Array<EntityId> stack{&memory::GetScratchAllocator()};
  stack.PushLast(model_id);
  while (!stack.IsEmpty()) {
    const auto parent{stack.TakeLast()};
    const auto* parent_transform{
        manager.GetComponent<transform::TransformComponent>(parent)};
    manager.ForEachChild<geometry::ModelNodeComponent,
                         transform::TransformComponent>(
        [&](EntityId id, geometry::ModelNodeComponent& node,
            transform::TransformComponent& transform) {
          if (node.model_entity_id != model_id) return;
          transform.global = parent_transform->global * transform.local;
          stack.PushLast(id);
        }, parent);
    manager.ForEachChild<geometry::MeshComponent, transform::TransformComponent>(
        [&](EntityId id, geometry::MeshComponent& mesh,
            transform::TransformComponent& transform) {
          if (mesh.model_entity_id != model_id) return;
          transform.root_entity_id = model_transform->root_entity_id;
          transform.global = parent_transform->global * transform.local;
          packet->RegisterNewGeometry(id, &mesh, &transform);
        }, parent);
  }
}

void FireModelLoaded(EntityId root_entity_id) {
  if (!EntityManager::Get().IsEntity(root_entity_id)) {
    return;
  }

  event::EventManager::Get().FireEvent<ModelLoadedEvent>(root_entity_id);
}
}  // namespace

EntityId ModelHandler::GenerateStatic(
    CTStringView model_path, resource::ResourceLifeSpan life_span) const {
  return GenerateStatic(
      resource::GenerateResourceIdFromPath<resource::StaticModelResource>(
          model_path), life_span, kInvalidEntityId, kInvalidEntityId,
      math::Mat4{1.0f}, math::Mat4{1.0f});
}

EntityId ModelHandler::GenerateStatic(
    resource::StaticModelResourceId model_id,
    resource::ResourceLifeSpan life_span, EntityId parent_id,
    EntityId hierarchy_root, const math::Mat4& local,
    const math::Mat4& global) const {
  COMET_PROFILE("ModelHandler::GenerateStatic");

  auto& entity_manager{EntityManager::Get()};
  const auto id{parent_id == kInvalidEntityId
                    ? entity_manager.Generate()
                    : entity_manager.GenerateInScopeOf(parent_id)};
  if (id == kInvalidEntityId) return id;
  if (parent_id == kInvalidEntityId) hierarchy_root = id;
  AttachTransform(id, parent_id, hierarchy_root, local, global);
  if (!AttachStatic(id, hierarchy_root, model_id, life_span)) {
    entity_manager.Destroy(id);
    return kInvalidEntityId;
  }
  return id;
}

bool ModelHandler::AttachStatic(
    EntityId root_entity_id, EntityId hierarchy_root,
    resource::StaticModelResourceId model_id, resource::ResourceLifeSpan life_span) const {
  auto& entity_manager{EntityManager::Get()};
  if (!entity_manager.IsEntity(root_entity_id) ||
      !entity_manager.IsEntity(hierarchy_root)) return false;
  auto& geometry_manager{geometry::GeometryManager::Get()};
  auto model_cmp{geometry_manager.GenerateStaticModelComponent(
      root_entity_id, model_id, life_span)};

  if (!model_cmp.resource_handle) {
    return false;
  }

  const auto* model_resource{
      resource::ResourceManager::Get().GetStaticModels()->Get(
          model_cmp.resource_handle)};

  if (model_resource == nullptr) {
    geometry_manager.DestroyStaticModelComponent(&model_cmp);
    return false;
  }

  entity_manager.AddComponents(root_entity_id, TransferComponent(model_cmp));

  GenerateMeshChildren<internal::StaticGenerationJobParams>(
      root_entity_id, hierarchy_root, *model_resource, life_span,
      static_job_params_allocator_, OnStaticGeneration, "mesh_sta_");

  AfterEntityChanges([root_entity_id] {
    RegisterModelGeometry(root_entity_id);
    FireModelLoaded(root_entity_id);
  });

  return true;
}

EntityId ModelHandler::GenerateSkeletal(
    CTStringView model_path, resource::ResourceLifeSpan life_span) const {
  COMET_PROFILE("ModelHandler::GenerateSkeletal");

  auto& entity_manager{EntityManager::Get()};
  const auto id{entity_manager.Generate()};
  AttachTransform(id, kInvalidEntityId, id, math::Mat4{1.0f}, math::Mat4{1.0f});
  if (!AttachSkeletal(id, id, model_path, life_span)) {
    entity_manager.Destroy(id);
    return kInvalidEntityId;
  }
  return id;
}

bool ModelHandler::AttachSkeletal(
    EntityId root_entity_id, EntityId hierarchy_root,
    CTStringView model_path, resource::ResourceLifeSpan life_span) const {
  auto& entity_manager{EntityManager::Get()};
  if (!entity_manager.IsEntity(root_entity_id) ||
      !entity_manager.IsEntity(hierarchy_root)) return false;
  auto& geometry_manager{geometry::GeometryManager::Get()};
  auto model_cmp{geometry_manager.GenerateSkeletalModelComponent(
      root_entity_id, model_path, life_span)};

  if (!model_cmp.resource_handle) {
    return false;
  }

  const auto* model_resource{
      resource::ResourceManager::Get().GetSkeletalModels()->Get(
          model_cmp.resource_handle)};

  if (model_resource == nullptr) {
    geometry_manager.DestroySkeletalModelComponent(&model_cmp);
    return false;
  }

  auto skeleton_cmp{
      geometry_manager.GenerateSkeletonComponent(
          resource::SkeletonResourceId{model_resource->skeleton_id}, life_span)};

  if (!skeleton_cmp.resource_handle) {
    geometry_manager.DestroySkeletalModelComponent(&model_cmp);
    return false;
  }

  const auto* skeleton_resource{
      resource::ResourceManager::Get().GetSkeletons()->Get(
          skeleton_cmp.resource_handle)};

  if (skeleton_resource == nullptr) {
    geometry_manager.DestroySkeletonComponent(&skeleton_cmp);
    geometry_manager.DestroySkeletalModelComponent(&model_cmp);
    return false;
  }

  entity_manager.AddComponents(
      root_entity_id,
      TransferComponent(skeleton_cmp), TransferComponent(model_cmp),
      animation::AnimationManager::Get().GenerateAnimationComponent(
          animation::AnimationClipId::Invalid(), 1.0f, std::nullopt,
          life_span));

  GenerateMeshChildren<internal::SkeletalGenerationJobParams>(
      root_entity_id, hierarchy_root, *model_resource, life_span,
      skeletal_job_params_allocator_, OnSkeletalGeneration, "mesh_ske_");

  AfterEntityChanges([root_entity_id] {
    RegisterModelGeometry(root_entity_id);
    FireModelLoaded(root_entity_id);
  });

  return true;
}

void ModelHandler::DestroyStatic(EntityId entity_id) const {
  AfterEntityChanges([this, entity_id] { DestroyStaticNow(entity_id); });
}

void ModelHandler::DestroySkeletal(EntityId entity_id) const {
  AfterEntityChanges([this, entity_id] { DestroySkeletalNow(entity_id); });
}

void ModelHandler::DestroyStaticImmediate(EntityId entity_id) const {
  DestroyStaticNow(entity_id);
}

void ModelHandler::DestroySkeletalImmediate(EntityId entity_id) const {
  DestroySkeletalNow(entity_id);
}

void ModelHandler::OnInitialize() {
  scratch_allocator_.Initialize();
  static_job_params_allocator_.Initialize();
  skeletal_job_params_allocator_.Initialize();
}

void ModelHandler::OnShutdown() {
  skeletal_job_params_allocator_.Destroy();
  static_job_params_allocator_.Destroy();
  scratch_allocator_.Destroy();
}

void ModelHandler::DestroyStaticNow(EntityId entity_id) const {
  if (!EntityManager::Get().IsEntity(entity_id)) {
    return;
  }

  auto& entity_manager{EntityManager::Get()};
  auto& geometry_manager{geometry::GeometryManager::Get()};
  auto& physics_manager{physics::PhysicsManager::Get()};

  auto* model_cmp{
      entity_manager.GetComponent<geometry::StaticModelComponent>(entity_id)};
  auto* transform_root_cmp{
      entity_manager.GetComponent<transform::TransformRootComponent>(
          entity_id)};
  auto* transform_cmp{
      entity_manager.GetComponent<transform::TransformComponent>(entity_id)};

  if (model_cmp != nullptr) {
    geometry_manager.DestroyStaticModelComponent(model_cmp);
  }

  if (transform_root_cmp != nullptr) {
    physics_manager.DestroyTransformRootComponent(transform_root_cmp);
  }

  if (transform_cmp != nullptr) {
    physics_manager.DestroyTransformComponent(transform_cmp);
  }

  DestroyStaticChildren(entity_id);
  entity_manager.Destroy(entity_id);
}

void ModelHandler::DestroySkeletalNow(EntityId entity_id) const {
  if (!EntityManager::Get().IsEntity(entity_id)) {
    return;
  }

  auto& entity_manager{EntityManager::Get()};
  auto& geometry_manager{geometry::GeometryManager::Get()};
  auto& animation_manager{animation::AnimationManager::Get()};
  auto& physics_manager{physics::PhysicsManager::Get()};

  auto* model_cmp{
      entity_manager.GetComponent<geometry::SkeletalModelComponent>(entity_id)};
  auto* transform_root_cmp{
      entity_manager.GetComponent<transform::TransformRootComponent>(
          entity_id)};
  auto* transform_cmp{
      entity_manager.GetComponent<transform::TransformComponent>(entity_id)};
  auto* skeleton_cmp{
      entity_manager.GetComponent<geometry::SkeletonComponent>(entity_id)};
  auto* animation_cmp{
      entity_manager.GetComponent<animation::AnimationComponent>(entity_id)};

  if (model_cmp != nullptr) {
    geometry_manager.DestroySkeletalModelComponent(model_cmp);
  }

  if (transform_root_cmp != nullptr) {
    physics_manager.DestroyTransformRootComponent(transform_root_cmp);
  }

  if (transform_cmp != nullptr) {
    physics_manager.DestroyTransformComponent(transform_cmp);
  }

  if (skeleton_cmp != nullptr) {
    geometry_manager.DestroySkeletonComponent(skeleton_cmp);
  }

  if (animation_cmp != nullptr) {
    animation_manager.DestroyAnimationComponent(animation_cmp);
  }

  DestroySkeletalChildren(entity_id);
  entity_manager.Destroy(entity_id);
}

void ModelHandler::DestroyStaticChildren(EntityId entity_id) const {
  DestroyChildren(entity_id, [](auto& geometry_manager, auto* mesh_cmp) {
    geometry_manager.DestroyStaticMeshComponent(mesh_cmp);
  });
}

void ModelHandler::DestroySkeletalChildren(EntityId entity_id) const {
  DestroyChildren(entity_id, [](auto& geometry_manager, auto* mesh_cmp) {
    geometry_manager.DestroySkinnedMeshComponent(mesh_cmp);
  });
}

void ModelHandler::OnStaticGeneration(job::JobParamsHandle params_handle) {
  auto* params{
      static_cast<internal::StaticGenerationJobParams*>(params_handle)};

  COMET_ASSERT(params->id != kInvalidEntityId,
               "entity::ModelHandler::OnStaticGeneration", "invalid entity id",
               "entity_id", params->id);

  COMET_ASSERT(params->parent_id != kInvalidEntityId,
               "entity::ModelHandler::OnStaticGeneration",
               "invalid parent entity id", "parent_id", params->parent_id);

  COMET_ASSERT(params->mesh != nullptr,
               "entity::ModelHandler::OnStaticGeneration",
               "static mesh resource is null");

  const auto& mesh{*params->mesh};

  auto mesh_cmp{
      geometry::GeometryManager::Get().GenerateStaticMeshComponent(
          mesh, params->id, params->root_entity_id,
          params->material_resource_id)};

  transform::TransformComponent transform_cmp{};
  transform_cmp.root_entity_id = params->root_entity_id;
  transform_cmp.parent_entity_id = params->parent_id;

  if (!EntityManager::Get().AddChildComponents(
          params->id, transform_cmp.parent_entity_id, TransferComponent(mesh_cmp),
          transform_cmp,
          geometry::ModelMeshReferenceComponent{params->reference_index})) {
    geometry::GeometryManager::Get().DestroyStaticMeshComponent(&mesh_cmp);
  }
}

void ModelHandler::OnSkeletalGeneration(job::JobParamsHandle params_handle) {
  auto* params{
      static_cast<internal::SkeletalGenerationJobParams*>(params_handle)};

  COMET_ASSERT(params->id != kInvalidEntityId,
               "entity::ModelHandler::OnSkeletalGeneration",
               "invalid entity id", "entity_id", params->id);

  COMET_ASSERT(params->parent_id != kInvalidEntityId,
               "entity::ModelHandler::OnSkeletalGeneration",
               "invalid parent entity id", "parent_id", params->parent_id);

  COMET_ASSERT(params->mesh != nullptr,
               "entity::ModelHandler::OnSkeletalGeneration",
               "skinned mesh resource is null");

  const auto& mesh{*params->mesh};

  auto mesh_cmp{
      geometry::GeometryManager::Get().GenerateSkinnedMeshComponent(
          mesh, params->id, params->root_entity_id,
          params->material_resource_id)};

  transform::TransformComponent transform_cmp{};
  transform_cmp.root_entity_id = params->root_entity_id;
  transform_cmp.parent_entity_id = params->parent_id;
  transform_cmp.local = params->local;

  if (!EntityManager::Get().AddChildComponents(
          params->id, transform_cmp.parent_entity_id, TransferComponent(mesh_cmp),
          transform_cmp,
          geometry::ModelMeshReferenceComponent{params->reference_index})) {
    geometry::GeometryManager::Get().DestroySkinnedMeshComponent(&mesh_cmp);
  }
}
}  // namespace entity
}  // namespace comet
