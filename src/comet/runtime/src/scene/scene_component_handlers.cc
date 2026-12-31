// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "scene_component_handlers.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/logger/logging.h"
#include "comet/core/math/geometry.h"
#include "comet/runtime/camera/camera_manager.h"
#include "comet/runtime/entity/factory/entity_factory_manager.h"
#include "comet/runtime/light/light_manager.h"

namespace comet {
namespace scene {
bool SceneLoadBatch::Run(const std::atomic_bool* cancelled) const {
  return internal::RunSceneJobs(
      requests_.GetSize(), 1, "scene_load", [&](usize i) {
        if (cancelled && cancelled->load()) return false;
        const auto& request{requests_[i]};
        return request.load(request.handler, request.entry);
      });
}

const void* SceneComponentContext::FindGameValues(
    resource::ResourceTypeName name, const void* type, u32 index,
    usize& row) const {
  if (!tables_) return nullptr;

  // Cooked tables and their owner indices are sorted and unique.
  const auto pos{LowerBoundIndex(
      *tables_, name, [](const internal::PreparedTable& table,
                       resource::ResourceTypeName key) {
        return resource::GetComponentName(*table.source) < key;
      })};
  if (pos == tables_->GetSize()) return nullptr;
  const auto& table{(*tables_)[pos]};
  if (table.type != type || resource::GetComponentName(*table.source) != name)
    return nullptr;

  const auto& indices{table.source->entity_indices};
  row = LowerBoundIndex(indices, index);
  if (row == indices.GetSize() || indices[row] != index) return nullptr;
  return table.values;
}

namespace internal {
namespace {
constexpr usize kMeshesPerBatch{64};
}  // namespace

bool ReportComponentError(const resource::SceneComponentTable& table,
                          const schar* reason) {
  COMET_LOG_ERROR(LoggerType::Core, "GameComponentHandler", reason,
                  "component", resource::GetComponentName(table));
  return false;
}

bool ReportComponentError(const resource::SceneComponentTable& table,
                          const resource::SceneResource& scene, u32 index,
                          ComponentValidationResult failure) {
  const auto name{resource::GetComponentName(table)};
  const auto owner{scene.entities[index].id};
  if (failure.related_component) {
    COMET_LOG_ERROR(LoggerType::Core, "GameComponentHandler", failure.reason,
                    "component", name, "entity_id", owner, "entity_index", index,
                    "related_component", failure.related_component);
  } else {
    COMET_LOG_ERROR(LoggerType::Core, "GameComponentHandler", failure.reason,
                    "component", name, "entity_id", owner, "entity_index", index,
                    "owner_count", table.entity_indices.GetSize());
  }
  return false;
}

bool ReportPrismError(
    const resource::SceneComponentTable& table,
    const resource::SceneResource& scene, u32 index,
    const prism::ValidationDiagnostic& diagnostic) {
  schar message[prism::kValidationMessageCapacity]{};
  diagnostic.violation.Format(message, sizeof(message));
  COMET_LOG_ERROR(
      LoggerType::Core, "GameComponentHandler", message, "component",
      resource::GetComponentName(table), "entity_id", scene.entities[index].id,
      "entity_index", index, "property", diagnostic.GetPath().data());
  return false;
}

GameComponentHandler::~GameComponentHandler() {
  // A decode or ordering failure can leave an incomplete execution plan.
  const bool ordered{order_.GetSize() == tables_.GetSize()};
  for (usize i{tables_.GetSize()}; i > 0; --i) {
    auto& table{ordered ? *order_[i - 1] : tables_[i - 1]};
    if (table.state) table.release(table.state, *tables_.GetAllocator());
  }
}

bool GameComponentHandler::Decode(const resource::SceneResource& scene,
                                  const SceneComponentRegistry* registry) {
  if (scene.components.IsEmpty()) return true;
  tables_.Reserve(scene.components.GetSize());
  // Charge all game tables against one load budget, including nested values.
  if (!registry) {
    return ReportComponentError(scene.components[0], "unregistered component");
  }

  auto limits{registry->limits_};
  for (const auto& source : scene.components) {
    const auto name{resource::GetComponentName(source)};
    const auto* entry{registry->Find(name)};
    if (!entry) return ReportComponentError(source, "unregistered component");
    auto& table{tables_.EmplaceLast()};
    table.source = &source;
    serialization::BinaryReader reader{
        source.data.GetData(), source.data.GetSize(), tables_.GetAllocator(),
        limits.storage, limits.elements};
    reader.SetCollectionLimit(limits.collection, limits.byte_collection);
    if (!entry->decode(table, scene, reader)) return false;
    limits.storage = reader.GetRemainingStorage();
    limits.elements = reader.GetRemainingElements();
  }

  // No relationship may observe a partially decoded or unchecked table.
  for (const auto& table : tables_) {
    if (!table.validate(table, scene, tables_)) return false;
  }
  return OrderTables();
}

bool GameComponentHandler::OrderTables() {
  order_.Reserve(tables_.GetSize());
  while (order_.GetSize() < tables_.GetSize()) {
    const auto before{order_.GetSize()};
    const PreparedTable* blocked{nullptr};
    for (auto& table : tables_) {
      if (table.scheduled) continue;
      if (table.ready && !table.ready(tables_)) {
        blocked = &table;
        continue;
      }
      order_.PushLast(&table);
      table.scheduled = true;
    }
    if (order_.GetSize() == before) {
      return ReportComponentError(*blocked->source, "cyclic handler order");
    }
  }
  return true;
}

void GameComponentHandler::Collect(SceneLoadBatch& batch) {
  for (auto* table : order_) {
    if (table->collect) table->collect(table->state, batch);
  }
}

bool GameComponentHandler::Prepare() {
  for (auto* table : order_) {
    if (table->prepare && !table->prepare(table->state)) {
      return ReportComponentError(*table->source, "preparation failed");
    }
  }
  return true;
}

bool GameComponentHandler::Attach(const InstantiationContext& context) const {
  for (const auto* table : order_) {
    if (!table->attach(*table, context.scene, tables_, context.entities)) {
      return false;
    }
  }
  return true;
}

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

void GeometryHandler::Collect(const resource::SceneResource& scene,
                                    SceneLoadBatch& batch) {
  for (const auto& entry : scene.static_models) dependencies.Add(entry.model_id);
  for (const auto& entry : scene.meshes) {
    if (entry.skeletal_model_id) {
      rigs.Add(entry.skeletal_model_id);
    } else {
      dependencies.Add(entry.model_id);
    }
  }
  // Mixed models contribute one resource read and one lease per model.
  for (const auto& entry : scene.skinned_meshes) rigs.Add(entry.model_id);
  rigs.Queue(batch, *resource::ResourceManager::Get().GetSkeletalModels());
  dependencies.Queue(batch, *resource::ResourceManager::Get().GetStaticModels());
}

bool GeometryHandler::Prepare(const resource::SceneResource& scene) {
  return PrepareRigid(scene) && PrepareSkinned(scene);
}

bool GeometryHandler::Attach(InstantiationContext& context) {
  return AttachRigid(context) && AttachSkinned(context);
}

bool GeometryHandler::PrepareRigid(const resource::SceneResource& scene) {
  const auto& meshes{scene.meshes};
  mesh_sources.Resize(meshes.GetSize());
  return RunSceneJobs(meshes.GetSize(), kMeshesPerBatch, "scene_meshes",
                      [&](usize i) {
    const auto& entry{meshes[i]};
    auto& source{mesh_sources[i]};
    if (entry.skeletal_model_id) {
      source.mesh = resource::TryResolveStaticMesh(
          rigs.Get(entry.skeletal_model_id), entry.mesh_id, source.material_id);
    } else {
      source.mesh = resource::TryResolveStaticMesh(
          dependencies.Get(entry.model_id), entry.mesh_id, source.material_id);
    }
    if (!source.mesh) {
      COMET_LOG_ERROR(LoggerType::Core, "GeometryHandler::Prepare",
                      "invalid scene mesh subasset", "entity", entry.entity_index,
                      "mesh_id", entry.mesh_id);
      return false;
    }
    return true;
  });
}

bool GeometryHandler::AttachRigid(InstantiationContext& context) {
  const auto& scene{context.scene};
  const auto& factories{entity::EntityFactoryManager::Get()};
  const auto* models{factories.GetModel()};
  const auto* meshes{factories.GetMesh()};
  for (const auto& entry : scene.static_models) {
    const auto i{entry.entity_index};
    if (!models->AttachStatic(context.entities[i], context.roots[i],
                              entry.model_id,
                              resource::ResourceLifeSpan::Manual))
      return false;
  }
  for (usize i{0}; i < scene.meshes.GetSize(); ++i) {
    const auto& source{mesh_sources[i]};
    if (!meshes->AttachStatic(context.entities[scene.meshes[i].entity_index],
                              *source.mesh, source.material_id))
      return false;
  }
  return true;
}

void SkeletonHandler::Collect(const resource::SceneResource& scene,
                              SceneLoadBatch& batch) {
  auto& resources{resource::ResourceManager::Get()};
  for (const auto& entry : scene.skeletons) skeletons.Add(entry.skeleton_id);
  for (const auto& entry : scene.animations) clips.Add(entry.clip_id);
  skeletons.Queue(batch, *resources.GetSkeletons());
  clips.Queue(batch, *resources.GetAnimationClips());
}

bool SkeletonHandler::Prepare(const resource::SceneResource& scene) {
  for (const auto& entry : scene.skeletons) {
    const auto* playback{
        resource::FindSceneComponent(scene.animations, entry.entity_index)};
    if (!playback) continue;

    const auto& skeleton{skeletons.Get(entry.skeleton_id).skeleton};
    const auto& clip{clips.Get(playback->clip_id).clip};
    if (!clip.frame_count || !clip.frames_per_second ||
        clip.samples.GetSize() != clip.frame_count) {
      return false;
    }
    for (const auto& sample : clip.samples) {
      if (sample.joint_poses.GetSize() != skeleton.joints.GetSize()) {
        return false;
      }
    }
  }
  return true;
}

bool SkeletonHandler::Attach(InstantiationContext& context) {
  auto& manager{entity::EntityManager::Get()};
  auto& geometry{geometry::GeometryManager::Get()};
  auto& animations{animation::AnimationManager::Get()};
  for (const auto& entry : context.scene.skeletons) {
    auto skeleton{geometry.GenerateSkeletonComponent(entry.skeleton_id)};
    if (!skeleton.resource_handle) return false;

    const auto* playback{resource::FindSceneComponent(
        context.scene.animations, entry.entity_index)};
    // A skeleton without a clip still needs bind-pose animation state.
    auto animation{animations.GenerateAnimationComponent(
        playback ? playback->clip_id : animation::AnimationClipId::Invalid(),
        playback ? playback->speed : 1.0f,
        !playback || playback->loop_mode == SceneLoopMode::Inherit
            ? std::nullopt
            : std::optional<bool>{playback->loop_mode == SceneLoopMode::Loop})};
    if (playback && !animation.clip_handle) {
      geometry.DestroySkeletonComponent(&skeleton);
      return false;
    }

    // Time spent waiting for publication must not advance the animation.
    animation.start_time = context.start_time;
    manager.AddComponents(context.entities[entry.entity_index],
                          entity::TransferComponent(skeleton),
                          entity::TransferComponent(animation));
  }
  return true;
}

bool GeometryHandler::PrepareSkinned(const resource::SceneResource& scene) {
  const auto count{scene.skinned_meshes.GetSize()};
  skin_sources.Resize(count);
  return RunSceneJobs(count, kMeshesPerBatch, "scene_skins", [&](usize i) {
    const auto& entry{scene.skinned_meshes[i]};
    const auto& model{rigs.Get(entry.model_id)};
    const auto* skeleton{
        resource::FindSceneComponent(scene.skeletons, entry.skeleton_index)};
    if (!skeleton ||
        model.skeleton_id != resource::GetRaw(skeleton->skeleton_id)) {
      return false;
    }
    auto& source{skin_sources[i]};
    source.mesh = resource::TryResolveSkinnedMesh(model, entry.mesh_id,
                                                   source.material_id);
    return source.mesh != nullptr;
  });
}

bool GeometryHandler::AttachSkinned(InstantiationContext& context) {
  const auto& scene{context.scene};
  const auto& factories{entity::EntityFactoryManager::Get()};
  const auto* meshes{factories.GetMesh()};
  for (usize i{0}; i < skin_sources.GetSize(); ++i) {
    const auto& source{skin_sources[i]};
    const auto& entry{scene.skinned_meshes[i]};
    if (!meshes->AttachSkinned(context.entities[entry.entity_index],
                               *source.mesh, source.material_id,
                               context.entities[entry.skeleton_index]))
      return false;
  }
  return true;
}

bool LightHandler::CanAttach(const resource::SceneResource& scene) const {
  return scene.lights.IsEmpty() || light::LightManager::Get().IsRunning();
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
    descr.props.type = data.type;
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

bool CameraHandler::CanAttach(const resource::SceneResource& scene) const {
  return scene.cameras.IsEmpty() ||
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
