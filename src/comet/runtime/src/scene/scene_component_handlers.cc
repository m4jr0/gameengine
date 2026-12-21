// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet_runtime_pch.h"
#include "scene_component_handlers.h"

#include "comet/core/logger/logging.h"
#include "comet/core/math/geometry.h"
#include "comet/runtime/camera/camera_manager.h"
#include "comet/runtime/entity/factory/entity_factory_manager.h"
#include "comet/runtime/light/light_manager.h"

namespace comet {
namespace scene {
namespace internal {
namespace {
// Reserve once. Growing an array on frame scratch retains every old buffer
// until the frame ends.
template <auto Member>
usize CountSources(const resource::SceneResource& scene) {
  usize count{0};
  for (const auto& entry : scene.entities) {
    if (entry.*Member) ++count;
  }
  return count;
}
}  // namespace

bool TransformHandler::Attach(InstantiationContext& context) {
  const auto& scene{context.scene};
  const auto count{scene.entities.GetSize()};
  auto& roots{context.roots};
  auto& globals{context.globals};
  roots.Reserve(count);
  globals.Reserve(count);
  for (usize i{0}; i < count; ++i) {
    const auto& entry{scene.entities[i]};
    const auto id{context.entities[i]};
    const auto local{math::ComposeTransform(entry.transform.position,
                                            entry.transform.rotation,
                                            entry.transform.scale)};
    const bool is_root{entry.parent_index == resource::kSceneRootIndex};
    const auto parent{is_root ? entity::kInvalidEntityId
                              : context.entities[entry.parent_index]};
    const auto root{is_root ? id : roots[entry.parent_index]};
    const auto global{is_root ? local : globals[entry.parent_index] * local};
    entity::AttachTransform(id, parent, root, local, global);
    roots.PushLast(root);
    globals.PushLast(global);
  }
  return true;
}

bool StaticGeometryHandler::Prepare(const InstantiationContext& context) {
  const auto& scene{context.scene};
  auto* models{resource::ResourceManager::Get().GetStaticModels()};
  // Hold a reference to each distinct dependency before touching the ECS.
  mesh_sources.Reserve(
      CountSources<&resource::SceneResourceEntity::mesh_model_id>(scene));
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
      dependency = dependencies.TryGet(model_id);
    }
    if (entry.mesh_model_id) {
      const auto* model{models->Get(*dependency)};
      auto& source{mesh_sources.EmplaceLast()};
      if (model == nullptr ||
          (source.mesh = resource::TryResolveStaticMesh(
               *model, entry.mesh_id, source.material_id)) == nullptr) {
        COMET_LOG_ERROR(LoggerType::Core, "StaticGeometryHandler::Prepare",
                        "invalid scene mesh subasset", "model_id", model_id,
                        "mesh_id", entry.mesh_id);
        return false;
      }
    }
  }
  return true;
}

StaticGeometryHandler::~StaticGeometryHandler() {
  auto& resources{resource::ResourceManager::Get()};
  for (const auto& dependency : dependencies)
    resources.GetStaticModels()->Unload(dependency.value);
}

bool StaticGeometryHandler::Attach(InstantiationContext& context) {
  const auto& scene{context.scene};
  const auto& factories{entity::EntityFactoryManager::Get()};
  const auto* models{factories.GetModel()};
  const auto* meshes{factories.GetMesh()};
  // Prepare appends only mesh entries, in authored order.
  usize mesh_index{0};
  for (usize i{0}; i < scene.entities.GetSize(); ++i) {
    const auto& entry{scene.entities[i]};
    const auto id{context.entities[i]};
    if (entry.static_model_id &&
        !models->AttachStatic(id, context.roots[i], entry.static_model_id,
                              resource::ResourceLifeSpan::Manual))
      return false;
    if (entry.mesh_model_id) {
      const auto& source{mesh_sources[mesh_index++]};
      if (!meshes->AttachStatic(id, *source.mesh, source.material_id))
        return false;
    }
  }
  return true;
}

bool SkeletonHandler::Prepare(const InstantiationContext& context) {
  const auto& scene{context.scene};
  const auto start_time{context.start_time};
  auto& resources{resource::ResourceManager::Get()};
  auto& geometry_manager{geometry::GeometryManager::Get()};
  auto& animation_manager{animation::AnimationManager::Get()};
  sources.Reserve(
      CountSources<&resource::SceneResourceEntity::skeleton_id>(scene));
  for (usize i{0}; i < scene.entities.GetSize(); ++i) {
    const auto& entry{scene.entities[i]};
    if (!entry.skeleton_id) continue;
    auto& source{sources.EmplaceLast()};
    source.entity_index = i;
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
  return true;
}

SkeletonHandler::~SkeletonHandler() {
  auto& geometry_manager{geometry::GeometryManager::Get()};
  auto& animation_manager{animation::AnimationManager::Get()};
  for (auto& source : sources) {
    geometry_manager.DestroySkeletonComponent(&source.skeleton);
    animation_manager.DestroyAnimationComponent(&source.animation);
  }
}

bool SkeletonHandler::Attach(InstantiationContext& context) {
  auto& manager{entity::EntityManager::Get()};
  for (auto& source : sources) {
    manager.AddComponents(context.entities[source.entity_index],
                          source.skeleton, source.animation);
    source.skeleton.resource_handle.Invalidate();
    source.animation.clip_handle.Invalidate();
  }
  return true;
}

bool SkinnedMeshHandler::Prepare(const InstantiationContext& context) {
  const auto& scene{context.scene};
  auto& resources{resource::ResourceManager::Get()};
  auto* skeletal_models{resources.GetSkeletalModels()};
  skin_sources.Reserve(
      CountSources<&resource::SceneResourceEntity::skinned_model_id>(scene));
  for (usize i{0}; i < scene.entities.GetSize(); ++i) {
    const auto& entry{scene.entities[i]};
    if (!entry.skinned_model_id) continue;
    auto& source{skin_sources.EmplaceLast()};
    source.entity_index = i;
    auto* dependency{skeletal_dependencies.TryGet(entry.skinned_model_id)};
    if (!dependency) {
      const auto loaded{skeletal_models->Load(entry.skinned_model_id)};
      if (!loaded) {
        return false;
      }
      skeletal_dependencies.Set(entry.skinned_model_id, loaded);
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

SkinnedMeshHandler::~SkinnedMeshHandler() {
  auto& resources{resource::ResourceManager::Get()};
  for (const auto& dependency : skeletal_dependencies)
    resources.GetSkeletalModels()->Unload(dependency.value);
}

bool SkinnedMeshHandler::Attach(InstantiationContext& context) {
  const auto& scene{context.scene};
  const auto& factories{entity::EntityFactoryManager::Get()};
  const auto* meshes{factories.GetMesh()};
  for (const auto& source : skin_sources) {
    const auto& entry{scene.entities[source.entity_index]};
    if (!meshes->AttachSkinned(context.entities[source.entity_index],
                               *source.mesh, source.material_id,
                               context.entities[entry.skeleton_index]))
      return false;
  }
  return true;
}

bool LightHandler::Prepare(const InstantiationContext& context) const {
  return context.scene.lights.IsEmpty() || light::LightManager::Get().IsRunning();
}

bool LightHandler::Attach(InstantiationContext& context) {
  const auto& scene{context.scene};
  auto& light_manager{light::LightManager::Get()};
  for (const auto& entry : scene.lights) {
    const auto owner{context.entities[entry.entity_index]};
    const auto& data{entry.data};
    const auto& transform{context.globals[entry.entity_index]};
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
  return true;
}

bool CameraHandler::Prepare(const InstantiationContext& context) const {
  return context.scene.cameras.IsEmpty() ||
         camera::CameraManager::Get().IsRunning();
}

bool CameraHandler::Attach(InstantiationContext& context) {
  const auto& scene{context.scene};
  auto& camera_manager{camera::CameraManager::Get()};
  for (const auto& entry : scene.cameras) {
    const auto owner{context.entities[entry.entity_index]};
    const auto& data{entry.data};
    const auto& transform{context.globals[entry.entity_index]};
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
    if (data.is_main) context.main_camera = handle;
  }
  return true;
}

void CameraHandler::Activate(camera::CameraHandle handle) {
  if (handle && camera::CameraManager::Get().IsAlive(handle))
    camera::CameraManager::Get().SetMainCamera(handle);
}
}  // namespace internal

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

}  // namespace scene
}  // namespace comet
