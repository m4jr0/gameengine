// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_ENTITY_FACTORY_HANDLER_ENTITY_MODEL_HANDLER_H_
#define COMET_RUNTIME_ENTITY_FACTORY_HANDLER_ENTITY_MODEL_HANDLER_H_

#include "comet/core/container/map.h"
#include "comet/core/essentials.h"
#include "comet/core/job/job.h"
#include "comet/core/job/job_utils.h"
#include "comet/core/job/scheduler.h"
#include "comet/core/string/c_string.h"
#include "comet/core/string/tstring.h"
#include "comet/data/resource/common.h"
#include "comet/data/resource/model/model_resource.h"
#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/entity/factory/handler/entity_handler.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/frame/frame_packet.h"
#include "comet/runtime/geometry/component/mesh_component.h"
#include "comet/runtime/geometry/geometry_manager.h"
#include "comet/runtime/geometry/mesh.h"
#include "comet/runtime/memory/allocator/free_list_allocator.h"
#include "comet/runtime/memory/memory_tag.h"
#include "comet/runtime/physics/physics_manager.h"
#include "comet/runtime/transform/component/transform_component.h"

namespace comet {
namespace entity {
namespace internal {
struct StaticGenerationJobParams {
  resource::ResourceLifeSpan life_span{resource::ResourceLifeSpan::Manual};
  EntityId id{kInvalidEntityId};
  EntityId root_entity_id{kInvalidEntityId};
  EntityId parent_id{kInvalidEntityId};
  const resource::StaticMeshResource* mesh{nullptr};
  resource::MaterialResourceId material_resource_id{};
  u32 reference_index{0};
};

struct SkeletalGenerationJobParams {
  resource::ResourceLifeSpan life_span{resource::ResourceLifeSpan::Manual};
  EntityId id{kInvalidEntityId};
  EntityId root_entity_id{kInvalidEntityId};
  EntityId parent_id{kInvalidEntityId};
  const resource::SkinnedMeshResource* mesh{nullptr};
  math::Mat4 local{1.0f};
  resource::MaterialResourceId material_resource_id{};
  u32 reference_index{0};
};
}  // namespace internal

class ModelHandler : public Handler {
 public:
  ModelHandler() = default;
  ModelHandler(const ModelHandler&) = delete;
  ModelHandler(ModelHandler&&) = delete;
  ModelHandler& operator=(const ModelHandler&) = delete;
  ModelHandler& operator=(ModelHandler&&) = delete;
  ~ModelHandler() override = default;

  // The caller supplies the model entity and its transform hierarchy.
  // Imported descendants are generated under id. Attach once per model root.
  [[nodiscard]] bool AttachStatic(EntityId id, EntityId hierarchy_root,
                                  resource::StaticModelResourceId model_id,
                                  resource::ResourceLifeSpan life_span) const;
  [[nodiscard]] bool AttachSkeletal(EntityId id, EntityId hierarchy_root,
                                    CTStringView model_path,
                                    resource::ResourceLifeSpan life_span) const;

  EntityId GenerateStatic(CTStringView model_path,
                          resource::ResourceLifeSpan life_span =
                              resource::ResourceLifeSpan::Manual) const;

  EntityId GenerateStatic(resource::StaticModelResourceId model_id,
                          resource::ResourceLifeSpan life_span,
                          EntityId parent_id, EntityId hierarchy_root,
                          const math::Mat4& local,
                          const math::Mat4& global) const;

  EntityId GenerateSkeletal(CTStringView model_path,
                            resource::ResourceLifeSpan life_span =
                                resource::ResourceLifeSpan::Manual) const;

  void DestroyStatic(EntityId entity_id) const;
  void DestroySkeletal(EntityId entity_id) const;

  void DestroyStaticImmediate(EntityId entity_id) const;
  void DestroySkeletalImmediate(EntityId entity_id) const;

 protected:
  void OnInitialize() override;
  void OnShutdown() override;

 private:
  static constexpr usize kMaxConcurrentJobs_{10};
  static constexpr usize kGenerationScratchCapacity_{4096};

  // Model jobs can overlap and suspend across frames. Their temporary
  // arrays are returned individually once the corresponding jobs finish.
  mutable memory::FiberFreeListAllocator scratch_allocator_{
      256, 64, memory::kEngineMemoryTagModelScratch};

  mutable memory::FiberFreeListAllocator static_job_params_allocator_{
      sizeof(internal::StaticGenerationJobParams), kGenerationScratchCapacity_,
      memory::kEngineMemoryTagStaticModelJobs};

  mutable memory::FiberFreeListAllocator skeletal_job_params_allocator_{
      sizeof(internal::SkeletalGenerationJobParams),
      kGenerationScratchCapacity_, memory::kEngineMemoryTagSkeletalModelJobs};

  void DestroyStaticNow(EntityId entity_id) const;
  void DestroySkeletalNow(EntityId entity_id) const;

  void DestroyStaticChildren(EntityId current_entity_id) const;
  void DestroySkeletalChildren(EntityId current_entity_id) const;

  static void OnStaticGeneration(job::JobParamsHandle params_handle);
  static void OnSkeletalGeneration(job::JobParamsHandle params_handle);

  template <typename Params, typename Model, typename Allocator, typename JobFn>
  void GenerateMeshChildren(
      EntityId root_entity_id, EntityId hierarchy_root, const Model& model,
      resource::ResourceLifeSpan life_span, Allocator& params_allocator,
      JobFn job_fn, [[maybe_unused]] const schar* debug_label_prefix) const {
    auto& entity_manager{EntityManager::Get()};
    auto& scheduler{job::Scheduler::Get()};

    Array<EntityId> node_ids{&scratch_allocator_};
    node_ids.Reserve(model.nodes.GetSize());
    for (usize i{0}; i < model.nodes.GetSize(); ++i) {
      const auto& node{model.nodes[i]};
      const auto parent{node.parent_index == resource::kInvalidModelNodeIndex
                            ? root_entity_id : node_ids[node.parent_index]};
      const auto id{entity_manager.GenerateInScopeOf(root_entity_id)};
      node_ids.PushLast(id);
      transform::TransformComponent transform_cmp{};
      transform_cmp.root_entity_id = hierarchy_root;
      transform_cmp.parent_entity_id = parent;
      transform_cmp.local = node.local;
      entity_manager.AddChildComponents(
          id, parent, transform_cmp,
          geometry::ModelNodeComponent{root_entity_id, static_cast<u32>(i)});
    }

    // A skinned mesh's vertices and palette are in model space. Its first
    // imported node is already accounted for at cook time; repeated references
    // retain their relative placement. Rigid meshes still use node-local data.
    Array<math::Mat4> skin_corrections{&scratch_allocator_};
    if constexpr (is_same_v<Params, internal::SkeletalGenerationJobParams>) {
      Array<math::Mat4> globals{&scratch_allocator_};
      globals.Reserve(model.nodes.GetSize());
      for (const auto& node : model.nodes) {
        globals.PushLast(node.parent_index == resource::kInvalidModelNodeIndex
                             ? node.local : globals[node.parent_index] * node.local);
      }
      skin_corrections.Resize(model.meshes.GetSize());
      Array<bool> seen{&scratch_allocator_};
      seen.Resize(model.meshes.GetSize());
      for (const auto& reference : model.mesh_references) {
        if (model.meshes[reference.mesh_index].type != geometry::MeshType::Skinned ||
            seen[reference.mesh_index]) continue;
        skin_corrections[reference.mesh_index] =
            math::GetInverse(globals[reference.node_index]);
        seen[reference.mesh_index] = true;
      }
    }

    Params* params_to_free[kMaxConcurrentJobs_]{};

    job::CounterGuard guard{};
    usize job_count{0};

    auto flush_jobs{[&]() {
      guard.Wait();

      for (usize i{0}; i < job_count; ++i) {
        auto* param{params_to_free[i]};
        param->~Params();
        params_allocator.Deallocate(param);
      }
      job_count = 0;
    }};

    for (usize i{0}; i < model.mesh_references.GetSize(); ++i) {
      const auto& reference{model.mesh_references[i]};
      const auto& mesh{model.meshes[reference.mesh_index]};
      auto* params{params_allocator.template AllocateOneAndPopulate<Params>()};

      params->life_span = life_span;
      params->id = entity_manager.GenerateInScopeOf(root_entity_id);
      params->root_entity_id = root_entity_id;
      params->parent_id = node_ids[reference.node_index];
      params->mesh = &mesh;
      params->material_resource_id = reference.material_resource_id;
      params->reference_index = static_cast<u32>(i);
      if constexpr (is_same_v<Params, internal::SkeletalGenerationJobParams>) {
        if (mesh.type == geometry::MeshType::Skinned) {
          params->local = skin_corrections[reference.mesh_index];
        }
      }

#ifdef COMET_FIBER_DEBUG_LABEL
      schar debug_label[fiber::Fiber::kDebugLabelMaxLen_ + 1]{'\0'};
      constexpr auto max_len{fiber::Fiber::kDebugLabelMaxLen_};
      const auto prefix_len{GetLength(debug_label_prefix)};

      Copy(debug_label, debug_label_prefix, max_len);
      ConvertToStr(mesh.internal_id, debug_label + prefix_len,
                   max_len - prefix_len);
#else
      schar* debug_label{nullptr};
#endif  // COMET_FIBER_DEBUG_LABEL

      scheduler.Kick(job::GenerateJobDescr(job::JobPriority::Normal, job_fn,
                                           params, job::JobStackSize::Normal,
                                           guard.GetCounter(), debug_label));

      params_to_free[job_count++] = params;
      if (job_count == kMaxConcurrentJobs_) flush_jobs();
    }

    flush_jobs();
  }

  template <typename DestroyMeshComponentFn>
  void DestroyChildren(EntityId root_entity_id,
                       DestroyMeshComponentFn destroy_mesh) const {
    auto& entity_manager{EntityManager::Get()};
    auto& geometry_manager{geometry::GeometryManager::Get()};
    auto& physics_manager{physics::PhysicsManager::Get()};
    auto* packet{frame::FrameManager::Get().GetLogicFramePacket()};

    auto children{Array<EntityId>::WithCapacity(&scratch_allocator_, 64)};

    Array<EntityId> stack{&scratch_allocator_};
    stack.PushLast(root_entity_id);
    while (!stack.IsEmpty()) {
      const auto parent{stack.TakeLast()};
      entity_manager.ForEachChild<geometry::MeshComponent,
                                  transform::TransformComponent>(
          [&](EntityId child, geometry::MeshComponent& mesh_cmp,
              transform::TransformComponent& transform_cmp) {
            if (mesh_cmp.model_entity_id != root_entity_id) return;
            if (mesh_cmp.mesh_handle) {
              const auto* mesh{
                  static_cast<const geometry::GeometryManager&>(geometry_manager)
                      .TryGet(mesh_cmp.mesh_handle)};
              if (mesh != nullptr) {
                packet->RegisterRemovedGeometry(child, mesh_cmp.model_entity_id,
                                                mesh->handle);
              }
            }
            destroy_mesh(geometry_manager, &mesh_cmp);
            physics_manager.DestroyTransformComponent(&transform_cmp);
            children.PushLast(child);
          }, parent);
      entity_manager.ForEachChild<geometry::ModelNodeComponent,
                                  transform::TransformComponent>(
          [&](EntityId child, geometry::ModelNodeComponent& node_cmp,
              transform::TransformComponent& transform_cmp) {
            if (node_cmp.model_entity_id != root_entity_id) return;
            physics_manager.DestroyTransformComponent(&transform_cmp);
            children.PushLast(child);
            stack.PushLast(child);
          }, parent);
    }
    while (!children.IsEmpty()) entity_manager.Destroy(children.TakeLast());
  }
};
}  // namespace entity
}  // namespace comet

#endif  // COMET_RUNTIME_ENTITY_FACTORY_HANDLER_ENTITY_MODEL_HANDLER_H_
