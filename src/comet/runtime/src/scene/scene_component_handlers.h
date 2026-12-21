// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SRC_SCENE_SCENE_COMPONENT_HANDLERS_H_
#define COMET_RUNTIME_SRC_SCENE_SCENE_COMPONENT_HANDLERS_H_

#include "comet/runtime/scene/scene_instance.h"
#include "comet/runtime/animation/animation_manager.h"
#include "comet/runtime/geometry/geometry_manager.h"
#include "comet/runtime/resource/resource_manager.h"

namespace comet {
namespace scene {
namespace internal {
// Borrowed only for the synchronous load. No handler or context reference
// may escape into an ECS continuation.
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
  bool Prepare(const InstantiationContext&) const { return true; }
  bool Attach(InstantiationContext& context);
};

class StaticGeometryHandler {
 public:
  explicit StaticGeometryHandler(memory::Allocator& scratch)
      : dependencies{&scratch}, mesh_sources{&scratch} {}
  ~StaticGeometryHandler();
  bool Prepare(const InstantiationContext& context);
  bool Attach(InstantiationContext& context);

 private:
  using ModelHandle = resource::StaticModelResourceHandler::LoadedHandle;
  struct MeshSource {
    const resource::StaticMeshResource* mesh{nullptr};
    resource::MaterialResourceId material_id{};
  };
  Map<resource::StaticModelResourceId, ModelHandle> dependencies;
  Array<MeshSource> mesh_sources;
};

class SkeletonHandler {
 public:
  explicit SkeletonHandler(memory::Allocator& scratch) : sources{&scratch} {}
  ~SkeletonHandler();
  bool Prepare(const InstantiationContext& context);
  bool Attach(InstantiationContext& context);

 private:
  struct Source {
    usize entity_index{0};
    geometry::SkeletonComponent skeleton{};
    animation::AnimationComponent animation{};
  };
  Array<Source> sources;
};

class SkinnedMeshHandler {
 public:
  explicit SkinnedMeshHandler(memory::Allocator& scratch)
      : skeletal_dependencies{&scratch}, skin_sources{&scratch} {}
  ~SkinnedMeshHandler();
  bool Prepare(const InstantiationContext& context);
  bool Attach(InstantiationContext& context);

 private:
  using SkeletalHandle = resource::SkeletalModelResourceHandler::LoadedHandle;
  struct SkinSource {
    usize entity_index{0};
    const resource::SkinnedMeshResource* mesh{nullptr};
    resource::MaterialResourceId material_id{};
  };
  Map<resource::SkeletalModelResourceId, SkeletalHandle> skeletal_dependencies;
  Array<SkinSource> skin_sources;
};

struct LightHandler {
  explicit LightHandler(memory::Allocator&) {}
  bool Prepare(const InstantiationContext& context) const;
  bool Attach(InstantiationContext& context);
};

struct CameraHandler {
  explicit CameraHandler(memory::Allocator&) {}
  bool Prepare(const InstantiationContext& context) const;
  bool Attach(InstantiationContext& context);
  static void Activate(camera::CameraHandle handle);
};

// One instance of each handler per load. Short-circuit on failure and
// release prepared references in reverse order, including partial loads.
template <typename... Handlers>
class ComponentHandlers : private Handlers... {
 public:
  explicit ComponentHandlers(memory::Allocator& scratch) : Handlers{scratch}... {}
  ComponentHandlers(const ComponentHandlers&) = delete;
  ComponentHandlers& operator=(const ComponentHandlers&) = delete;

  bool Prepare(const InstantiationContext& context) {
    return (Handlers::Prepare(context) && ...);
  }

  bool Attach(InstantiationContext& context) {
    return (Handlers::Attach(context) && ...);
  }
};

// Transforms provide globals and roots. Skeletons precede their meshes.
using SceneComponentHandlers =
    ComponentHandlers<TransformHandler, SkeletonHandler, StaticGeometryHandler,
                      SkinnedMeshHandler, LightHandler, CameraHandler>;
}  // namespace internal
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SRC_SCENE_SCENE_COMPONENT_HANDLERS_H_
