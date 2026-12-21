// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet/runtime/scene/scene_instance.h"

#include "comet/core/logger/logging.h"
#include "comet/core/math/geometry.h"
#include "comet/runtime/animation/animation_manager.h"
#include "comet/runtime/camera/camera_manager.h"
#include "comet/runtime/continuation/continuation_manager.h"
#include "comet/runtime/entity/factory/entity_factory_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/light/light_manager.h"
#include "comet/runtime/resource/resource_manager.h"
#include "comet_runtime_pch.h"

namespace comet {
namespace scene {
namespace {
bool HasLogicFrame() noexcept {
  const auto& frame_manager{frame::FrameManager::Get()};
  return frame_manager.IsRunning() &&
         frame_manager.GetLogicFramePacket() != nullptr;
}

bool CanMutateScene() noexcept {
  return HasLogicFrame() && resource::ResourceManager::Get().IsRunning() &&
         entity::EntityManager::Get().IsRunning() &&
         entity::EntityFactoryManager::Get().IsRunning() &&
         geometry::GeometryManager::Get().IsRunning() &&
         ContinuationManager::Get().IsRunning();
}

bool CanCreateSceneObjects(const resource::SceneResource& scene) {
  return (scene.lights.IsEmpty() || light::LightManager::Get().IsRunning()) &&
         (scene.cameras.IsEmpty() || camera::CameraManager::Get().IsRunning());
}
}  // namespace

// Temporary resource references and resolved sources for a single load.
// Mesh pointers are borrowed from the retained model resources.
struct SceneInstance::InstantiationData {
  using ModelHandle = resource::StaticModelResourceHandler::LoadedHandle;
  using SkeletalHandle = resource::SkeletalModelResourceHandler::LoadedHandle;

  struct MeshSource {
    const resource::StaticMeshResource* mesh{nullptr};
    resource::MaterialResourceId material_id{};
  };

  struct SkinSource {
    const resource::SkinnedMeshResource* mesh{nullptr};
    resource::MaterialResourceId material_id{};
    geometry::SkeletonComponent skeleton{};
    animation::AnimationComponent animation{};
  };

  explicit InstantiationData(memory::Allocator* allocator)
      : dependencies{allocator},
        retained{allocator},
        mesh_sources{allocator},
        skeletal_dependencies{allocator},
        skeletal_retained{allocator},
        skin_sources{allocator} {}

  bool PrepareStaticModels(const resource::SceneResource& scene);
  bool PrepareSkeletalModels(const resource::SceneResource& scene,
                             f64 start_time);
  void Release();

  Map<resource::StaticModelResourceId, ModelHandle> dependencies;
  Array<ModelHandle> retained;
  Array<MeshSource> mesh_sources;
  Map<resource::SkeletalModelResourceId, SkeletalHandle> skeletal_dependencies;
  Array<SkeletalHandle> skeletal_retained;
  Array<SkinSource> skin_sources;
};

bool SceneInstance::CanInstantiate() const noexcept {
  return state_ == SceneInstanceState::Empty && CanMutateScene();
}

bool SceneInstance::Instantiate(resource::SceneResourceId id) {
  if (!id || !CanInstantiate()) return false;

  auto* scenes{resource::ResourceManager::Get().GetScenes()};
  const auto handle{scenes->Load(id)};
  if (!handle) return false;

  const auto* scene{scenes->Get(handle)};
  const auto& frame_manager{frame::FrameManager::Get()};
  const auto* packet{frame_manager.GetLogicFramePacket()};
  InstantiationData data{&allocator_};

  bool valid{scene != nullptr && CanCreateSceneObjects(*scene) &&
             data.PrepareStaticModels(*scene) &&
             data.PrepareSkeletalModels(*scene, packet->time + packet->lag)};

  if (valid) {
    valid = CreateEntities(*scene, data);
    // Even a partial creation must pass the fence before rollback.
    rollback_ = !valid;
    fence_.Begin();
    state_ = SceneInstanceState::Loading;
  }

  data.Release();
  scenes->Unload(handle);
  return valid;
}

bool SceneInstance::InstantiationData::PrepareStaticModels(
    const resource::SceneResource& scene) {
  auto* models{resource::ResourceManager::Get().GetStaticModels()};
  // Hold a reference to each distinct dependency before touching the ECS.
  mesh_sources.Resize(scene.entities.GetSize());
  for (usize i{0}; i < scene.entities.GetSize(); ++i) {
    const auto& entry{scene.entities[i]};
    const auto model_id{entry.static_model_id ? entry.static_model_id
                                              : entry.mesh_model_id};
    if (!model_id) continue;
    const auto* dependency{dependencies.TryGet(model_id)};
    if (dependency == nullptr) {
      const auto loaded{models->Load(model_id)};
      if (!loaded) {
        return false;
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
        return false;
      }
    }
  }
  return true;
}

bool SceneInstance::InstantiationData::PrepareSkeletalModels(
    const resource::SceneResource& scene, f64 start_time) {
  auto& resources{resource::ResourceManager::Get()};
  auto& geometry_manager{geometry::GeometryManager::Get()};
  auto& animation_manager{animation::AnimationManager::Get()};
  auto* skeletal_models{resources.GetSkeletalModels()};
  skin_sources.Resize(scene.entities.GetSize());
  for (usize i{0}; i < scene.entities.GetSize(); ++i) {
    const auto& entry{scene.entities[i]};
    auto& source{skin_sources[i]};
    if (entry.skeleton_id) {
      source.skeleton =
          geometry_manager.GenerateSkeletonComponent(entry.skeleton_id);
      if (!source.skeleton.resource_handle) {
        return false;
      }
      source.animation = animation_manager.GenerateAnimationComponent(
          entry.animation_id, entry.animation_speed,
          entry.animation_loop_mode == 0
              ? std::nullopt
              : std::optional<bool>{entry.animation_loop_mode == 2});
      source.animation.start_time = start_time;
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
          return false;
        }
        for (const auto& sample : clip->clip.samples) {
          if (sample.joint_poses.GetSize() !=
              skeleton->skeleton.joints.GetSize()) {
            return false;
          }
        }
      }
    }
    if (!entry.skinned_model_id) continue;
    auto* dependency{skeletal_dependencies.TryGet(entry.skinned_model_id)};
    if (!dependency) {
      const auto loaded{skeletal_models->Load(entry.skinned_model_id)};
      if (!loaded) {
        return false;
      }
      skeletal_dependencies.Set(entry.skinned_model_id, loaded);
      skeletal_retained.PushLast(loaded);
      dependency = skeletal_dependencies.TryGet(entry.skinned_model_id);
    }
    const auto* model{skeletal_models->Get(*dependency)};
    if (!model ||
        model->skeleton_id !=
            resource::GetRaw(
                scene.entities[entry.skeleton_index].skeleton_id) ||
        !(source.mesh = resource::TryResolveSkinnedMesh(
              *model, entry.skinned_mesh_id, source.material_id))) {
      return false;
    }
  }
  return true;
}

void SceneInstance::InstantiationData::Release() {
  auto& resources{resource::ResourceManager::Get()};
  auto& geometry_manager{geometry::GeometryManager::Get()};
  auto& animation_manager{animation::AnimationManager::Get()};
  for (auto& source : skin_sources) {
    geometry_manager.DestroySkeletonComponent(&source.skeleton);
    animation_manager.DestroyAnimationComponent(&source.animation);
  }
  for (const auto dependency : skeletal_retained)
    resources.GetSkeletalModels()->Unload(dependency);
  for (const auto dependency : retained)
    resources.GetStaticModels()->Unload(dependency);
}

bool SceneInstance::CreateEntities(const resource::SceneResource& scene,
                                   InstantiationData& data) {
  auto& manager{entity::EntityManager::Get()};
  const auto count{scene.entities.GetSize()};
  entities_.Reserve(count);
  if (count) entity_ids_.Reserve(count);

  // Every ID participates in rollback, including forward references.
  for (const auto& entry : scene.entities) {
    const auto id{manager.Generate()};
    entities_.PushLast(id);
    entity_ids_.Set(entry.id, id);
  }

  Array<entity::EntityId> roots{&allocator_};
  Array<math::Mat4> globals{&allocator_};
  roots.Reserve(count);
  globals.Reserve(count);
  for (usize i{0}; i < count; ++i) {
    const auto& entry{scene.entities[i]};
    const auto id{entities_[i]};
    const auto local{math::ComposeTransform(entry.transform.position,
                                            entry.transform.rotation,
                                            entry.transform.scale)};
    const bool is_root{entry.parent_index == resource::kSceneRootIndex};
    const auto parent{is_root ? entity::kInvalidEntityId
                              : entities_[entry.parent_index]};
    const auto root{is_root ? id : roots[entry.parent_index]};
    const auto global{is_root ? local : globals[entry.parent_index] * local};
    entity::AttachTransform(id, parent, root, local, global);
    roots.PushLast(root);
    globals.PushLast(global);
  }

  if (!AttachGeometry(scene, data, roots)) return false;
  CreateLights(scene, globals);
  CreateCameras(scene, globals);
  return true;
}

bool SceneInstance::AttachGeometry(const resource::SceneResource& scene,
                                   InstantiationData& data,
                                   const Array<entity::EntityId>& roots) {
  const auto& factories{entity::EntityFactoryManager::Get()};
  const auto* models{factories.GetModel()};
  const auto* meshes{factories.GetMesh()};
  for (usize i{0}; i < scene.entities.GetSize(); ++i) {
    const auto& entry{scene.entities[i]};
    const auto id{entities_[i]};
    if (entry.skeleton_id) {
      auto& source{data.skin_sources[i]};
      entity::EntityManager::Get().AddComponents(id, source.skeleton,
                                                source.animation);
      source.skeleton.resource_handle.Invalidate();
      source.animation.clip_handle.Invalidate();
    }
    if (entry.static_model_id &&
        !models->AttachStatic(id, roots[i], entry.static_model_id,
                              resource::ResourceLifeSpan::Manual))
      return false;
    if (entry.mesh_model_id) {
      const auto& source{data.mesh_sources[i]};
      if (!meshes->AttachStatic(id, *source.mesh, source.material_id))
        return false;
    }
    if (entry.skinned_model_id) {
      const auto& source{data.skin_sources[i]};
      if (!meshes->AttachSkinned(id, *source.mesh, source.material_id,
                                 entities_[entry.skeleton_index]))
        return false;
    }
  }
  return true;
}

void SceneInstance::CreateLights(const resource::SceneResource& scene,
                                 const Array<math::Mat4>& globals) {
  auto& light_manager{light::LightManager::Get()};
  for (const auto& entry : scene.lights) {
    const auto owner{entities_[entry.entity_index]};
    const auto& data{entry.data};
    const auto& transform{globals[entry.entity_index]};
    light::LightDescr descr{};
    descr.entity_id = owner;
    descr.props.type = static_cast<light::LightType>(data.type);
    descr.props.position = math::Vec3{transform[3]};
    descr.props.direction = math::GetNormalizedCopy(-math::Vec3{transform[2]});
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
    entity::EntityManager::Get().AddComponents(
        owner, light::OwnedLightComponent{light_manager.Generate(descr)});
  }
}

void SceneInstance::CreateCameras(const resource::SceneResource& scene,
                                  const Array<math::Mat4>& globals) {
  auto& camera_manager{camera::CameraManager::Get()};
  for (const auto& entry : scene.cameras) {
    const auto owner{entities_[entry.entity_index]};
    const auto& data{entry.data};
    const auto& transform{globals[entry.entity_index]};
    camera::CameraDescr descr{};
    descr.pose.position = math::Vec3{transform[3]};
    descr.pose.rotation = math::ExtractRotation(transform);
    descr.reset_pose = descr.pose;
    descr.fov = data.fov;
    descr.z_near = data.near_plane;
    descr.z_far = data.far_plane;
    const auto handle{camera_manager.Generate(descr)};
    entity::EntityManager::Get().AddComponents(
        owner, camera::OwnedCameraComponent{handle});
    if (data.is_main) main_camera_ = handle;
  }
}

bool SceneInstance::Unload() {
  if (state_ != SceneInstanceState::Loaded || !CanMutateScene()) return false;
  DestroyEntities();
  return true;
}

void SceneInstance::Update() {
  if (state_ == SceneInstanceState::Loading && fence_.Poll()) {
    state_ = SceneInstanceState::Loaded;
    if (rollback_)
      DestroyEntities();
    else if (main_camera_ && camera::CameraManager::Get().IsAlive(main_camera_))
      camera::CameraManager::Get().SetMainCamera(main_camera_);
  } else if (state_ == SceneInstanceState::Unloading && fence_.Poll()) {
    Clear();
  }
}

entity::EntityId SceneInstance::GetEntity(SceneEntityId id) const {
  if (state_ != SceneInstanceState::Loaded) return entity::kInvalidEntityId;
  const auto* entity{entity_ids_.TryGet(id)};
  if (!entity || !entity::EntityManager::Get().IsEntity(*entity))
    return entity::kInvalidEntityId;
  return *entity;
}

camera::CameraHandle SceneInstance::GetCamera(SceneEntityId id) const {
  const auto owner{GetEntity(id)};
  if (owner == entity::kInvalidEntityId) return {};
  const auto* camera{entity::EntityManager::Get()
                         .GetComponent<camera::OwnedCameraComponent>(owner)};
  return camera ? camera->handle : camera::CameraHandle{};
}

light::LightHandle SceneInstance::GetLight(SceneEntityId id) const {
  const auto owner{GetEntity(id)};
  if (owner == entity::kInvalidEntityId) return {};
  const auto* light{entity::EntityManager::Get()
                        .GetComponent<light::OwnedLightComponent>(owner)};
  return light ? light->handle : light::LightHandle{};
}

void SceneInstance::DestroyEntities() {
  auto& manager{entity::EntityManager::Get()};
  // The ECS retires owned components at the same flush as their entities.
  for (usize i{entities_.GetSize()}; i > 0; --i) {
    const auto id{entities_[i - 1]};
    if (manager.IsEntity(id)) manager.Destroy(id);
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
  entities_ = Array<entity::EntityId>{&allocator_};
  entity_ids_ = Map<SceneEntityId, entity::EntityId>{&allocator_};
}
}  // namespace scene
}  // namespace comet
