// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_RESOURCE_RESOURCE_MANAGER_H_
#define COMET_RUNTIME_RESOURCE_RESOURCE_MANAGER_H_

#include "comet/core/container/map.h"
#include "comet/core/essentials.h"
#include "comet/core/memory/memory.h"
#include "comet/core/string/tstring.h"
#include "comet/runtime/manager.h"
#include "comet/runtime/memory/allocator/free_list_allocator.h"
#include "comet/runtime/memory/allocator/tagged_allocator.h"
#include "comet/runtime/memory/memory_tag.h"
#include "comet/runtime/resource/animation/animation_resource_handler.h"
#include "comet/runtime/resource/material/material_resource_handler.h"
#include "comet/runtime/resource/model/model_resource_handler.h"
#include "comet/runtime/resource/prism/prism_resource_handler.h"
#include "comet/runtime/resource/scene/scene_resource_handler.h"
#include "comet/runtime/resource/resource_allocator.h"
#include "comet/runtime/resource/shader/shader_module_resource_handler.h"
#include "comet/runtime/resource/shader/shader_resource_handler.h"
#include "comet/runtime/resource/texture/texture_resource_handler.h"

namespace comet {
namespace resource {
class ResourceManager : public Manager {
 public:
  static ResourceManager& Get();

  ResourceManager() = default;
  ResourceManager(const ResourceManager&) = delete;
  ResourceManager(ResourceManager&&) = delete;
  ResourceManager& operator=(const ResourceManager&) = delete;
  ResourceManager& operator=(ResourceManager&&) = delete;
  ~ResourceManager() override = default;

  const TString& GetRootResourcePath() const;

  // Register game types during startup, before starting concurrent loads.
  // Repeated registration of the same C++ type returns its existing handler.
  template <PrismRecord T>
  // The first registration sets capacity and read limits for this type.
  [[nodiscard]] PrismResourceHandler<T>* RegisterPrism(
      usize capacity = 32, PrismReadLimits limits = {});

  template <PrismRecord T>
  [[nodiscard]] PrismResourceHandler<T>* GetPrism();

  SceneResourceHandler* GetScenes();
  MaterialResourceHandler* GetMaterials();
  StaticModelResourceHandler* GetStaticModels();
  SkeletalModelResourceHandler* GetSkeletalModels();
  SkeletonResourceHandler* GetSkeletons();
  AnimationClipResourceHandler* GetAnimationClips();
  ShaderModuleResourceHandler* GetShaderModules();
  ShaderResourceHandler* GetShaders();
  TextureResourceHandler* GetTextures();

 protected:
  void OnInitialize() override;
  void OnShutdown() override;

 private:
  struct PrismEntry {
    const void* type_key{nullptr};
    void* handler{nullptr};
    void (*destroy)(void*, memory::Allocator&){nullptr};
  };

  // A 32-bit resource type ID is insufficient to justify a C++ downcast.
  template <typename T>
  static inline u8 prism_type_key_{0};

  [[nodiscard]] ResourceHandlerDescr MakeHandlerDescr();
  void InitializeResourcesDirectory();
  void InitializeHandlers();
  void DestroyHandlers();

  TString root_resource_path_{};
  memory::TaggedSystemAllocator platform_allocator_{
      memory::kEngineMemoryTagResource};

  static constexpr usize kLifeSpanCapacity_{2 * 1024 * 1024};
  memory::FiberStackAllocator global_allocator_{
      kLifeSpanCapacity_,
      memory::kEngineMemoryTagResourceGlobal,
      memory::kEngineMemoryTagResourceGlobalExtended};

  memory::FiberStackAllocator scene_allocator_{
      kLifeSpanCapacity_,
      memory::kEngineMemoryTagResourceScene,
      memory::kEngineMemoryTagResourceSceneExtended};

  Map<ResourceTypeId, PrismEntry> prism_handlers_{};
  memory::UniquePtr<SceneResourceHandler> scenes_{nullptr};
  memory::UniquePtr<MaterialResourceHandler> materials_{nullptr};
  memory::UniquePtr<StaticModelResourceHandler> static_models_{nullptr};
  memory::UniquePtr<SkeletalModelResourceHandler> skeletal_models_{nullptr};
  memory::UniquePtr<SkeletonResourceHandler> skeletons_{nullptr};
  memory::UniquePtr<AnimationClipResourceHandler> animation_clips_{nullptr};
  memory::UniquePtr<ShaderModuleResourceHandler> shader_modules_{nullptr};
  memory::UniquePtr<ShaderResourceHandler> shaders_{nullptr};
  memory::UniquePtr<TextureResourceHandler> textures_{nullptr};

  memory::FiberFreeListAllocator ptr_allocator_{};
  internal::ResourceAllocator byte_allocator_{};
};

template <PrismRecord T>
PrismResourceHandler<T>* ResourceManager::GetPrism() {
  if (!IsRunning()) return nullptr;
  const auto* entry{prism_handlers_.TryGet(PrismResource<T>::kResourceTypeId)};
  if (!entry || entry->type_key != &prism_type_key_<T>) return nullptr;
  return static_cast<PrismResourceHandler<T>*>(entry->handler);
}

template <PrismRecord T>
PrismResourceHandler<T>* ResourceManager::RegisterPrism(
    usize capacity, PrismReadLimits limits) {
  using Handler = PrismResourceHandler<T>;
  constexpr auto id{PrismResource<T>::kResourceTypeId};
  if (!IsRunning() ||
      !capacity ||
      capacity == kInvalidSize ||
      id == kInvalidResourceTypeId)
    return nullptr;
  if (prism_handlers_.TryGet(id)) return GetPrism<T>();

  auto descr{MakeHandlerDescr()};
  descr.initial_capacity = capacity;
  // Destroying a free list releases its entire heap tag. Share one pool
  // across game types so no type can free another handler's storage.
  descr.instance_allocator = &ptr_allocator_;
  auto* handler{ptr_allocator_.AllocateOneAndPopulate<Handler>(descr, limits)};
  handler->Initialize();
  prism_handlers_.Set(
      id, PrismEntry{
              &prism_type_key_<T>, handler,
              [](void* ptr, memory::Allocator& allocator) {
                auto* typed{static_cast<Handler*>(ptr)};
                typed->Destroy();
                typed->~Handler();
                allocator.Deallocate(typed);
              }});
  return handler;
}
}  // namespace resource
}  // namespace comet

#endif  // COMET_RUNTIME_RESOURCE_RESOURCE_MANAGER_H_
