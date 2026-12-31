// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SRC_SCENE_SCENE_COMPONENT_HANDLERS_H_
#define COMET_RUNTIME_SRC_SCENE_SCENE_COMPONENT_HANDLERS_H_

#include "comet/runtime/animation/animation_manager.h"
#include "comet/runtime/geometry/geometry_manager.h"
#include "comet/runtime/resource/resource_manager.h"
#include "comet/runtime/scene/scene_component_registry.h"
#include "comet/runtime/scene/scene_instance.h"
#include "scene_load_batch.h"

namespace comet {
namespace scene {
namespace internal {
// Publication only. No frame or ECS references escape into preparation.
struct InstantiationContext {
  const resource::SceneResource& scene;
  const Array<entity::EntityId>& entities;
  Array<entity::EntityId> roots;
  Array<math::Mat4> globals;
  camera::CameraHandle& main_camera;
  f64 start_time;
};

struct TransformHandler {
  explicit TransformHandler(memory::Allocator&) {}
  bool Attach(InstantiationContext& context);
};

class StaticGeometryHandler {
 public:
  explicit StaticGeometryHandler(memory::Allocator& scratch)
      : dependencies{scratch}, mesh_sources{&scratch} {}
  void Collect(const resource::SceneResource& scene, SceneLoadBatch& batch);
  bool Prepare(const resource::SceneResource& scene);
  bool Attach(InstantiationContext& context);

 private:
  struct MeshSource {
    const resource::StaticMeshResource* mesh{nullptr};
    resource::MaterialResourceId material_id{};
  };
  SceneDependencies<resource::StaticModelResourceHandler> dependencies;
  Array<MeshSource> mesh_sources;
};

class SkeletonHandler {
 public:
  explicit SkeletonHandler(memory::Allocator& scratch)
      : skeletons{scratch}, clips{scratch} {}
  void Collect(const resource::SceneResource& scene, SceneLoadBatch& batch);
  bool Prepare(const resource::SceneResource& scene);
  bool Attach(InstantiationContext& context);

 private:
  SceneDependencies<resource::SkeletonResourceHandler> skeletons;
  SceneDependencies<resource::AnimationClipResourceHandler> clips;
};

class SkinnedMeshHandler {
 public:
  explicit SkinnedMeshHandler(memory::Allocator& scratch)
      : dependencies{scratch}, skin_sources{&scratch} {}
  void Collect(const resource::SceneResource& scene, SceneLoadBatch& batch);
  bool Prepare(const resource::SceneResource& scene);
  bool Attach(InstantiationContext& context);

 private:
  struct SkinSource {
    const resource::SkinnedMeshResource* mesh{nullptr};
    resource::MaterialResourceId material_id{};
  };
  SceneDependencies<resource::SkeletalModelResourceHandler> dependencies;
  Array<SkinSource> skin_sources;
};

struct LightHandler {
  explicit LightHandler(memory::Allocator&) {}
  bool CanAttach(const resource::SceneResource& scene) const;
  bool Attach(InstantiationContext& context);
};

struct CameraHandler {
  explicit CameraHandler(memory::Allocator&) {}
  bool CanAttach(const resource::SceneResource& scene) const;
  bool Attach(InstantiationContext& context);
  static void Activate(camera::CameraHandle handle);
};

// Dynamically registered tables use the same prepare/attach boundary as
// the built-ins. Decoded values live until publication or cancellation.
class GameComponentHandler {
 public:
  explicit GameComponentHandler(memory::Allocator& scratch)
      : tables_{&scratch}, order_{&scratch} {}
  GameComponentHandler(const GameComponentHandler&) = delete;
  GameComponentHandler& operator=(const GameComponentHandler&) = delete;
  ~GameComponentHandler();

  [[nodiscard]] bool Decode(const resource::SceneResource& scene,
                            const SceneComponentRegistry* registry);
  void Collect(SceneLoadBatch& batch);
  [[nodiscard]] bool Prepare();
  [[nodiscard]] bool Attach(const InstantiationContext& context) const;

 private:
  [[nodiscard]] bool OrderTables();
  // Keep the lookup sorted by name and execute in dependency order.
  Array<PreparedTable> tables_{};
  Array<PreparedTable*> order_{};
};

// One instance of each handler per load. Short-circuit on failure and
// release prepared references in reverse order, including partial loads.
template <typename... Handlers>
class ComponentHandlers : private Handlers... {
 public:
  explicit ComponentHandlers(memory::Allocator& scratch)
      : Handlers{scratch}..., batch_{scratch}, game_{scratch} {}
  ComponentHandlers(const ComponentHandlers&) = delete;
  ComponentHandlers& operator=(const ComponentHandlers&) = delete;

  [[nodiscard]] bool Prepare(const resource::SceneResource& scene,
                             const SceneComponentRegistry* registry,
                             const std::atomic_bool* cancelled) {
    const auto stopped{[cancelled] { return cancelled && cancelled->load(); }};
    if (stopped() || !game_.Decode(scene, registry)) return false;
    // Only independent resource reads may run ahead of the generated order.
    (CollectDependencies<Handlers>(scene), ...);
    game_.Collect(batch_);
    if (stopped() || !batch_.Run(cancelled)) return false;
    if (!((!stopped() && PrepareHandler<Handlers>(scene)) && ...)) return false;
    return !stopped() && game_.Prepare();
  }

  bool CanAttach(const resource::SceneResource& scene) const {
    return (CanAttachHandler<Handlers>(scene) && ...);
  }

  [[nodiscard]] bool Attach(InstantiationContext& context) {
    if (!(Handlers::Attach(context) && ...)) return false;
    return game_.Attach(context);
  }

 private:
  template <typename Handler>
  bool PrepareHandler(const resource::SceneResource& scene) {
    auto& handler{static_cast<Handler&>(*this)};
    if constexpr (requires { handler.Prepare(scene); }) {
      return handler.Prepare(scene);
    }
    return true;
  }

  template <typename Handler>
  bool CanAttachHandler(const resource::SceneResource& scene) const {
    const auto& handler{static_cast<const Handler&>(*this)};
    if constexpr (requires { handler.CanAttach(scene); }) {
      return handler.CanAttach(scene);
    }
    return true;
  }

  template <typename Handler>
  void CollectDependencies(const resource::SceneResource& scene) {
    auto& handler{static_cast<Handler&>(*this)};
    if constexpr (requires { handler.Collect(scene, batch_); }) {
      handler.Collect(scene, batch_);
    }
  }

  SceneLoadBatch batch_;
  GameComponentHandler game_;
};

}  // namespace internal
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SRC_SCENE_SCENE_COMPONENT_HANDLERS_H_
