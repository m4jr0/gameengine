// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet/runtime/scene/scene_instance.h"

#include "comet/core/logger/logging.h"
#include "comet/core/math/geometry.h"
#include "comet/runtime/animation/animation_manager.h"
#include "comet/runtime/camera/camera_manager.h"
#include "comet/runtime/entity/factory/entity_factory_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/light/light_manager.h"
#include "comet/runtime/resource/resource_manager.h"
#include "comet_runtime_pch.h"

namespace comet {
namespace scene {
bool SceneInstance::Instantiate(resource::SceneResourceId id) {
  if (state_ != SceneInstanceState::Empty || !id ||
      !frame::FrameManager::Get().IsRunning() ||
      frame::FrameManager::Get().GetLogicFramePacket() == nullptr) {
    return false;
  }

  auto& resources{resource::ResourceManager::Get()};
  auto* scenes{resources.GetScenes()};

  const auto handle{scenes->Load(id)};
  if (!handle) return false;

  const auto* scene{scenes->Get(handle)};
  auto* models{resources.GetStaticModels()};

  // Hold a reference to every distinct dependency before touching the ECS.
  // This also avoids repeatedly loading shared models from disk.
  using ModelHandle = resource::StaticModelResourceHandler::LoadedHandle;
  Map<resource::StaticModelResourceId, ModelHandle> dependencies{&allocator_};
  Array<ModelHandle> retained{&allocator_};

  struct MeshSource {
    const resource::StaticMeshResource* mesh{nullptr};
    resource::MaterialResourceId material_id{};
  };

  Array<MeshSource> mesh_sources{&allocator_};

  bool valid{
      scene != nullptr &&
      (scene->lights.IsEmpty() || light::LightManager::Get().IsRunning()) &&
      (scene->cameras.IsEmpty() || camera::CameraManager::Get().IsRunning())};

  if (valid) {
    mesh_sources.Resize(scene->entities.GetSize());
    for (usize i{0}; i < scene->entities.GetSize(); ++i) {
      const auto& entry{scene->entities[i]};
      const auto model_id{entry.static_model_id ? entry.static_model_id
                                                : entry.mesh_model_id};
      if (!model_id) continue;
      const auto* dependency{dependencies.TryGet(model_id)};
      if (dependency == nullptr) {
        const auto loaded{models->Load(model_id)};
        if (!loaded) {
          valid = false;
          break;
        }
        dependencies.Set(model_id, loaded);
        retained.PushLast(loaded);
        dependency = dependencies.TryGet(model_id);
      }
      if (entry.mesh_model_id) {
        const auto* model{models->Get(*dependency)};
        auto& source{mesh_sources[i]};
        if (model == nullptr ||
            (source.mesh = resource::TryResolveStaticMesh(
                 *model, entry.mesh_id, source.material_id)) == nullptr) {
          COMET_LOG_ERROR(LoggerType::Core, "SceneInstance::Instantiate",
                          "invalid scene mesh subasset", "model_id", model_id,
                          "mesh_id", entry.mesh_id);
          valid = false;
          break;
        }
      }
    }
  }

  auto& geometry_manager{geometry::GeometryManager::Get()};
  auto& animation_manager{animation::AnimationManager::Get()};
  auto* skeletal_models{resources.GetSkeletalModels()};
  using SkeletalHandle = resource::SkeletalModelResourceHandler::LoadedHandle;
  Map<resource::SkeletalModelResourceId, SkeletalHandle> skeletal_dependencies{
      &allocator_};
  Array<SkeletalHandle> skeletal_retained{&allocator_};
  struct SkinSource {
    const resource::SkinnedMeshResource* mesh{nullptr};
    resource::MaterialResourceId material_id{};
    geometry::SkeletonComponent skeleton{};
    animation::AnimationComponent animation{};
    entity::EntityId owner{entity::kInvalidEntityId};
  };
  Array<SkinSource> skin_sources{&allocator_};
  if (valid) {
    skin_sources.Resize(scene->entities.GetSize());
    for (usize i{0}; i < scene->entities.GetSize(); ++i) {
      const auto& entry{scene->entities[i]};
      auto& source{skin_sources[i]};
      if (entry.skeleton_id) {
        source.skeleton =
            geometry_manager.GenerateSkeletonComponent(entry.skeleton_id);
        if (!source.skeleton.resource_handle) {
          valid = false;
          break;
        }
        source.animation = animation_manager.GenerateAnimationComponent(
            entry.animation_id, entry.animation_speed,
            entry.animation_loop_mode == 0
                ? std::nullopt
                : std::optional<bool>{entry.animation_loop_mode == 2});
        const auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};
        source.animation.start_time = packet->time + packet->lag;
        if (entry.animation_id) {
          const auto* skeleton{
              resources.GetSkeletons()->Get(source.skeleton.resource_handle)};
          const auto* clip{source.animation.clip_handle
                               ? resources.GetAnimationClips()->Get(
                                     source.animation.clip_handle)
                               : nullptr};
          if (!skeleton || !clip || !clip->clip.frame_count ||
              !clip->clip.frames_per_second ||
              clip->clip.samples.GetSize() != clip->clip.frame_count) {
            valid = false;
            break;
          }
          for (const auto& sample : clip->clip.samples) {
            if (sample.joint_poses.GetSize() !=
                skeleton->skeleton.joints.GetSize()) {
              valid = false;
              break;
            }
          }
          if (!valid) break;
        }
      }
      if (!entry.skinned_model_id) continue;
      auto* dependency{skeletal_dependencies.TryGet(entry.skinned_model_id)};
      if (!dependency) {
        const auto loaded{skeletal_models->Load(entry.skinned_model_id)};
        if (!loaded) {
          valid = false;
          break;
        }
        skeletal_dependencies.Set(entry.skinned_model_id, loaded);
        skeletal_retained.PushLast(loaded);
        dependency = skeletal_dependencies.TryGet(entry.skinned_model_id);
      }
      const auto* model{skeletal_models->Get(*dependency)};
      if (!model ||
          model->skeleton_id !=
              resource::GetRaw(
                  scene->entities[entry.skeleton_index].skeleton_id) ||
          !(source.mesh = resource::TryResolveSkinnedMesh(
                *model, entry.skinned_mesh_id, source.material_id))) {
        valid = false;
        break;
      }
    }
  }

  if (valid) {
    auto& manager{entity::EntityManager::Get()};
    auto& physics{physics::PhysicsManager::Get()};
    const auto& factories{entity::EntityFactoryManager::Get()};
    const auto* factory{factories.GetModel()};
    const auto* mesh_factory{factories.GetMesh()};
    Array<entity::EntityId> roots{&allocator_};
    Array<math::Mat4> globals{&allocator_};
    entities_.Reserve(scene->entities.GetSize());
    if (!scene->entities.IsEmpty())
      entity_ids_.Reserve(scene->entities.GetSize());
    // Reserve skeleton entity IDs before creating any meshes. References are
    // independent of parent-first ordering, including forward references.
    for (usize i{0}; i < scene->entities.GetSize(); ++i)
      if (scene->entities[i].skeleton_id)
        skin_sources[i].owner = manager.Generate();
    roots.Reserve(scene->entities.GetSize());
    globals.Reserve(scene->entities.GetSize());
    for (usize i{0}; i < scene->entities.GetSize(); ++i) {
      const auto& entry{scene->entities[i]};
      const auto local{math::ComposeTransform(entry.transform.position,
                                              entry.transform.rotation,
                                              entry.transform.scale)};
      const bool is_root{entry.parent_index == resource::kSceneRootIndex};
      const auto parent{is_root ? entity::kInvalidEntityId
                                : entities_[entry.parent_index].id};
      auto root{is_root ? entity::kInvalidEntityId : roots[entry.parent_index]};
      const auto global{is_root ? local : globals[entry.parent_index] * local};
      auto kind{GeometryKind::None};
      entity::EntityId runtime_id{entity::kInvalidEntityId};
      if (entry.static_model_id) {
        kind = GeometryKind::Model;
        runtime_id = factory->GenerateStatic(entry.static_model_id,
                                             resource::ResourceLifeSpan::Manual,
                                             parent, root, local, global);
      } else if (entry.mesh_model_id) {
        kind = GeometryKind::Mesh;
        const auto& source{mesh_sources[i]};
        runtime_id = mesh_factory->GenerateStatic(
            *source.mesh, source.material_id, parent, root, local, global);
      } else if (entry.skinned_model_id) {
        kind = GeometryKind::SkinnedMesh;
        const auto& source{skin_sources[i]};
        runtime_id = mesh_factory->GenerateSkinned(
            *source.mesh, source.material_id,
            skin_sources[entry.skeleton_index].owner, parent, root, local,
            global);
      } else if (entry.skeleton_id) {
        kind = GeometryKind::Skeleton;
        auto& source{skin_sources[i]};
        runtime_id = source.owner;
        const auto transform{physics.GenerateTransformComponent(
            is_root ? runtime_id : root, parent, local, global)};
        if (is_root)
          manager.AddComponents(runtime_id, transform, source.skeleton,
                                source.animation,
                                physics.GenerateTransformRootComponent());
        else
          manager.AddChildComponents(runtime_id, parent, transform,
                                     source.skeleton, source.animation);
        source.skeleton.resource_handle.Invalidate();
        source.animation.clip_handle.Invalidate();
      } else {
        runtime_id = manager.Generate();
        if (is_root) {
          manager.AddComponents(runtime_id,
                                physics.GenerateTransformComponent(
                                    runtime_id, parent, local, global),
                                physics.GenerateTransformRootComponent());
        } else {
          manager.AddChildComponents(
              runtime_id, parent,
              physics.GenerateTransformComponent(root, parent, local, global));
        }
      }
      if (runtime_id == entity::kInvalidEntityId) {
        valid = false;
        break;
      }
      if (is_root) root = runtime_id;
      entities_.PushLast(Entity{runtime_id, kind});
      entity_ids_.Set(entry.id, runtime_id);
      roots.PushLast(root);
      globals.PushLast(global);
    }
    if (valid) {
      auto& light_manager{light::LightManager::Get()};
      auto& camera_manager{camera::CameraManager::Get()};
      for (const auto& entry : scene->lights) {
        auto& entity{entities_[entry.entity_index]};
        const auto& data{entry.data};
        const auto& transform{globals[entry.entity_index]};
        light::LightDescr descr{};
        descr.entity_id = entity.id;
        descr.props.type = static_cast<light::LightType>(data.type);
        descr.props.position = math::Vec3{transform[3]};
        descr.props.direction =
            math::GetNormalizedCopy(-math::Vec3{transform[2]});
        descr.props.color = data.color;
        descr.props.intensity = data.intensity;
        descr.props.range = data.range;
        descr.props.inner_angle = data.inner_angle;
        descr.props.outer_angle = data.outer_angle;
        descr.shadow = {data.shadows,
                        data.shadow_max_distance,
                        data.shadow_bias_constant,
                        data.shadow_bias_slope,
                        data.cascade_count,
                        data.cascade_lambda};
        entity.light = light_manager.Generate(descr);
      }
      for (const auto& entry : scene->cameras) {
        auto& entity{entities_[entry.entity_index]};
        const auto& data{entry.data};
        const auto& transform{globals[entry.entity_index]};
        camera::CameraDescr descr{};
        descr.pose.position = math::Vec3{transform[3]};
        descr.pose.rotation = math::ExtractRotation(transform);
        descr.reset_pose = descr.pose;
        descr.fov = data.fov;
        descr.z_near = data.near_plane;
        descr.z_far = data.far_plane;
        entity.camera = camera_manager.Generate(descr);
        if (data.is_main) main_camera_ = entity.camera;
      }
    }
    // Unused reserved IDs are not part of the rollback entity list.
    for (usize i{entities_.GetSize()}; i < skin_sources.GetSize(); ++i)
      if (skin_sources[i].owner != entity::kInvalidEntityId)
        manager.Destroy(skin_sources[i].owner);
    // Factory geometry registration runs after the entity changes fence.
    rollback_ = !valid;
    fence_.Begin();
    state_ = SceneInstanceState::Loading;
  }

  for (auto& source : skin_sources) {
    geometry_manager.DestroySkeletonComponent(&source.skeleton);
    animation_manager.DestroyAnimationComponent(&source.animation);
  }
  for (const auto dependency : skeletal_retained)
    skeletal_models->Unload(dependency);
  for (const auto dependency : retained) models->Unload(dependency);
  scenes->Unload(handle);
  return valid;
}

bool SceneInstance::Unload() {
  if (state_ != SceneInstanceState::Loaded ||
      !frame::FrameManager::Get().IsRunning() ||
      frame::FrameManager::Get().GetLogicFramePacket() == nullptr)
    return false;
  DestroyEntities();
  return true;
}

void SceneInstance::Update() {
  if (state_ == SceneInstanceState::Loading && fence_.Poll()) {
    state_ = SceneInstanceState::Loaded;
    if (rollback_)
      DestroyEntities();
    else if (main_camera_)
      camera::CameraManager::Get().SetMainCamera(main_camera_);
  } else if (state_ == SceneInstanceState::Unloading && fence_.Poll()) {
    Clear();
  }
}

entity::EntityId SceneInstance::GetEntity(SceneEntityId id) const {
  if (state_ != SceneInstanceState::Loaded) return entity::kInvalidEntityId;
  const auto* entity{entity_ids_.TryGet(id)};
  return entity == nullptr ? entity::kInvalidEntityId : *entity;
}

camera::CameraHandle SceneInstance::GetCamera(SceneEntityId id) const {
  const auto runtime_id{GetEntity(id)};
  for (const auto& entry : entities_)
    if (entry.id == runtime_id) return entry.camera;
  return {};
}

light::LightHandle SceneInstance::GetLight(SceneEntityId id) const {
  const auto runtime_id{GetEntity(id)};
  for (const auto& entry : entities_)
    if (entry.id == runtime_id) return entry.light;
  return {};
}

void SceneInstance::DestroyEntities() {
  auto& manager{entity::EntityManager::Get()};
  const auto& factories{entity::EntityFactoryManager::Get()};
  // Children before parents, including model-owned generated mesh children.
  for (usize i{entities_.GetSize()}; i > 0; --i) {
    const auto& entry{entities_[i - 1]};
    if (entry.light) light::LightManager::Get().Destroy(entry.light);
    if (entry.camera) camera::CameraManager::Get().Destroy(entry.camera);
    if (!manager.IsEntity(entry.id)) continue;
    if (entry.geometry == GeometryKind::Model)
      factories.GetModel()->DestroyStaticImmediate(entry.id);
    else if (entry.geometry == GeometryKind::Mesh)
      factories.GetMesh()->DestroyStaticImmediate(entry.id);
    else if (entry.geometry == GeometryKind::SkinnedMesh)
      factories.GetMesh()->DestroySkinnedImmediate(entry.id);
    else {
      if (entry.geometry == GeometryKind::Skeleton) {
        geometry::GeometryManager::Get().DestroySkeletonComponent(
            manager.GetComponent<geometry::SkeletonComponent>(entry.id));
        animation::AnimationManager::Get().DestroyAnimationComponent(
            manager.GetComponent<animation::AnimationComponent>(entry.id));
      }
      manager.Destroy(entry.id);
    }
  }
  fence_.Begin();
  state_ = SceneInstanceState::Unloading;
}

void SceneInstance::Clear() {
  main_camera_.Invalidate();
  entities_.Clear();
  entity_ids_.Clear();
  fence_.Reset();
  rollback_ = false;
  state_ = SceneInstanceState::Empty;
}

void SceneInstance::ResetForShutdown() {
  // Engine shutdown owns teardown of all ECS, geometry and resource pools.
  // No logic packet is guaranteed once the frame loop has stopped.
  Clear();
  entities_ = Array<Entity>{&allocator_};
  entity_ids_ = Map<SceneEntityId, entity::EntityId>{&allocator_};
}
}  // namespace scene
}  // namespace comet
