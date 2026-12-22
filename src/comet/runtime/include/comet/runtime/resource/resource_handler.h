// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_RESOURCE_RESOURCE_HANDLER_H_
#define COMET_RUNTIME_RESOURCE_RESOURCE_HANDLER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <type_traits>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/hash_set.h"
#include "comet/core/essentials.h"
#include "comet/core/fiber/fiber_primitive.h"
#include "comet/core/logger/logging.h"
#include "comet/core/memory/allocator/allocator.h"
#include "comet/core/memory/memory.h"
#include "comet/core/string/tstring.h"
#include "comet/core/type_trait.h"
#include "comet/data/resource/common.h"
#include "comet/data/resource/label/common_label.h"
#include "comet/data/resource/resource.h"
#include "comet/data/resource/resource_file.h"
#include "comet/data/resource/resource_id.h"
#include "comet/runtime/event/event.h"
#include "comet/runtime/event/event_manager.h"
#include "comet/runtime/frame/frame_event.h"
#include "comet/runtime/memory/allocator/free_list_allocator.h"
#include "comet/runtime/memory/memory_tag.h"
#include "comet/runtime/profiler/profiler.h"
#include "comet/runtime/resource/resource_file_loader.h"
#include "comet/runtime/resource/resource_handler_utils.h"
#include "comet/runtime/resource/runtime/loaded_resource_handle.h"
#include "comet/runtime/resource/runtime/resource_slots.h"
#include "comet/runtime/scene/scene_event.h"

namespace comet {
namespace resource {
namespace internal {
template <typename Handler>
class LoadedResourceScope {
 public:
  using LoadedHandle = typename Handler::LoadedHandle;

  LoadedResourceScope(Handler& handler, LoadedHandle handle) noexcept
      : handler_{&handler}, handle_{handle} {}

  LoadedResourceScope(const LoadedResourceScope&) = delete;
  LoadedResourceScope(LoadedResourceScope&& other) noexcept
      : handler_{other.handler_}, handle_{other.handle_} {
    other.handler_ = nullptr;
    other.handle_ = LoadedHandle::Invalid();
  }

  LoadedResourceScope& operator=(const LoadedResourceScope&) = delete;
  LoadedResourceScope& operator=(LoadedResourceScope&&) = delete;

  ~LoadedResourceScope() {
    if (handler_ != nullptr && handle_) {
      handler_->Unload(handle_);
    }
  }

 private:
  Handler* handler_{nullptr};
  LoadedHandle handle_{};
};
}  // namespace internal

struct ResourceHandlerDescr {
  memory::MemoryTag memory_tag{memory::kEngineMemoryTagUntagged};
  CTStringView root_path{};
  usize initial_capacity{kInvalidSize};
  internal::LifeSpanAllocators life_span_allocators{};
  memory::Allocator* ptr_allocator{nullptr};
  memory::Allocator* byte_allocator{nullptr};
};

template <typename Tag, typename T>
class ResourceHandler {
 public:
  static_assert(std::is_base_of_v<Resource, T>, "T must derive from Resource");

  using Id = ResourceIdT<Tag>;
  using ResourceType = T;
  using LoadedHandle = LoadedResourceHandle<Tag>;

  explicit ResourceHandler(const ResourceHandlerDescr& descr);
  ResourceHandler(const ResourceHandler&) = delete;
  ResourceHandler(ResourceHandler&&) = delete;
  ResourceHandler& operator=(const ResourceHandler&) = delete;
  ResourceHandler& operator=(ResourceHandler&&) = delete;
  virtual ~ResourceHandler();

  void Initialize();
  void Destroy();

  T* Get(LoadedHandle handle);
  const T* Get(LoadedHandle handle) const;

  [[nodiscard]] LoadedHandle Load(
      CTStringView path, ResourceLifeSpan life_span = ResourceLifeSpan::Manual);
  [[nodiscard]] LoadedHandle Load(
      Id id, ResourceLifeSpan life_span = ResourceLifeSpan::Manual);

  void Unload(LoadedHandle handle);

  template <typename Func>
  decltype(auto) WithLoaded(LoadedHandle handle, Func&& fn);

  template <typename Func>
  decltype(auto) WithLoaded(LoadedHandle handle, Func&& fn) const;

  template <typename Func>
  inline bool WithTemporaryLoad(Id id, Func&& fn);

  LoadedHandle RegisterDefaultResource(T* resource);

  virtual ResourceFile Pack(const T& resource,
                            CompressionMode compression_mode) = 0;
  virtual void Unpack(const ResourceFile& file, ResourceLifeSpan life_span,
                      T* resource) = 0;

 protected:
  static constexpr usize kDefaultResourceCapacity_{128};

  virtual void OnInitialize() {}

  virtual void OnDestroy() {}

  virtual void InitializeDefaults() {}

  virtual void DestroyDefaults() {}

  void ReleaseManagedResources();

  T* LoadInternal(Id id, ResourceLifeSpan life_span);
  void QueueForDeletion(T* resource);
  void DestroyDeleted();

  memory::Allocator* ResolveAllocator(memory::Allocator* default_allocator,
                                      ResourceLifeSpan life_span) const;

  void OnEvent(const event::Event& event);

  void RegisterEvents();
  void UnregisterEvents();

  mutable fiber::FiberMutex deleted_resources_mutex_{};

  event::EventListenerId scene_unloaded_listener_id_{};
  event::EventListenerId new_frame_listener_id_{};

  CTStringView root_path_{};

  memory::FiberFreeListAllocator resource_allocator_{};
  internal::LifeSpanAllocators life_span_allocators_{};

  internal::DefaultResources<T> defaults_{};
  internal::LoadingTracker<T> tracker_{};
  ResourceSlots<Tag, T> slots_{};
  HashSet<T*> deleted_resources_{};

  memory::Allocator* byte_allocator_{nullptr};

 private:
  bool is_initialized_{false};
};

template <typename Tag, typename T>
inline ResourceHandler<Tag, T>::ResourceHandler(
    const ResourceHandlerDescr& descr)
    : root_path_{descr.root_path},

      resource_allocator_{sizeof(T),
                          descr.initial_capacity != kInvalidSize
                              ? descr.initial_capacity
                              : kDefaultResourceCapacity_,
                          descr.memory_tag},
      life_span_allocators_{descr.life_span_allocators},

      defaults_{descr.ptr_allocator},
      tracker_{descr.ptr_allocator},
      slots_{descr.ptr_allocator, descr.initial_capacity != kInvalidSize
                                      ? descr.initial_capacity
                                      : kDefaultResourceCapacity_},
      byte_allocator_{descr.byte_allocator} {
  COMET_ASSERT(descr.ptr_allocator != nullptr,
               "ResourceHandler::ResourceHandler", "pointer allocator is null");
  COMET_ASSERT(descr.byte_allocator != nullptr,
               "ResourceHandler::ResourceHandler", "byte allocator is null");
  COMET_ASSERT(!descr.root_path.IsEmpty(), "ResourceHandler::ResourceHandler",
               "root path is empty");
  deleted_resources_ = HashSet<T*>::WithCapacity(descr.ptr_allocator, 64);
}

template <typename Tag, typename T>
inline ResourceHandler<Tag, T>::~ResourceHandler() {
  COMET_ASSERT(!is_initialized_, "ResourceHandler::~ResourceHandler",
               "resource handler is still initialized");
}

template <typename Tag, typename T>
inline void ResourceHandler<Tag, T>::Initialize() {
  COMET_ASSERT(!is_initialized_, "ResourceHandler::Initialize",
               "resource handler is already initialized");

  resource_allocator_.Initialize();
  defaults_.Initialize();
  tracker_.Initialize();
  slots_.Initialize();

  RegisterEvents();

  OnInitialize();
  InitializeDefaults();
  is_initialized_ = true;
}

template <typename Tag, typename T>
inline void ResourceHandler<Tag, T>::Destroy() {
  COMET_ASSERT(is_initialized_, "ResourceHandler::Destroy",
               "resource handler is not initialized");

  UnregisterEvents();
  ReleaseManagedResources();
  DestroyDeleted();
  DestroyDefaults();
  OnDestroy();

  defaults_.Destroy();
  tracker_.Destroy();
  slots_.Destroy();
  deleted_resources_.Release();
  resource_allocator_.Destroy();

  is_initialized_ = false;
}

template <typename Tag, typename T>
inline T* ResourceHandler<Tag, T>::Get(LoadedHandle handle) {
  COMET_ASSERT(handle, "ResourceHandler::Get",
               "loaded resource handle is invalid");
  return slots_.Get(handle);
}

template <typename Tag, typename T>
inline const T* ResourceHandler<Tag, T>::Get(LoadedHandle handle) const {
  COMET_ASSERT(handle, "ResourceHandler::Get",
               "loaded resource handle is invalid");
  return slots_.Get(handle);
}

template <typename Tag, typename T>
inline typename ResourceHandler<Tag, T>::LoadedHandle
ResourceHandler<Tag, T>::Load(CTStringView path, ResourceLifeSpan life_span) {
  return Load(Id{GenerateResourceIdFromPath<T>(path)}, life_span);
}

template <typename Tag, typename T>
inline typename ResourceHandler<Tag, T>::LoadedHandle
ResourceHandler<Tag, T>::Load(Id id, ResourceLifeSpan life_span) {
  COMET_PROFILE("ResourceHandler::Load");

  if (id.IsInvalid()) {
    return LoadedHandle::Invalid();
  }

  if (defaults_.TryGet(id.GetValue()) != nullptr) {
    // Default resources are pre-registered as immortal slot residents.
    const auto handle{slots_.TryGetHandle(id, ResourceLifeSpan::Immortal)};
    COMET_ASSERT(handle, "ResourceHandler::Load",
                 "default resource is not registered in slots", "resource_id",
                 id);

    return handle;
  }

  if (const auto handle{slots_.TryRetain(id, life_span)}; handle) {
    return handle;
  }

  bool is_already_loading;
  auto* loading_state{
      tracker_.RequestLoad(id.GetValue(), life_span, is_already_loading)};

  if (is_already_loading) {
    auto* resource{tracker_.Wait(loading_state)};

    if (resource == nullptr) {
      return LoadedHandle::Invalid();
    }

    const auto handle{slots_.TryRetain(Id{resource->id}, life_span)};

    COMET_ASSERT(handle, "ResourceHandler::Load",
                 "finished loading resource could not be retained",
                 "resource_id", resource->id, "life_span",
                 GetResourceLifeSpanLabel(life_span), "life_span_value",
                 ToUnderlying(life_span));

    if (!handle) {
      QueueForDeletion(resource);
      return LoadedHandle::Invalid();
    }

    return handle;
  }

  const auto handle{slots_.Acquire(
      id, life_span,
      [this](Id resource_id, ResourceLifeSpan resource_life_span) {
        return LoadInternal(resource_id, resource_life_span);
      },
      [this](T* duplicate_resource) { QueueForDeletion(duplicate_resource); })};

  auto* resource{slots_.Get(handle)};
  COMET_ASSERT(!handle || resource != nullptr, "ResourceHandler::Load",
               "loaded handle resolved to null resource", "resource_id", id,
               "life_span", GetResourceLifeSpanLabel(life_span),
               "life_span_value", ToUnderlying(life_span));

  tracker_.Finish(loading_state, resource);
  tracker_.Release(loading_state);

  return handle;
}

template <typename Tag, typename T>
inline void ResourceHandler<Tag, T>::Unload(LoadedHandle handle) {
  COMET_ASSERT(handle, "ResourceHandler::Unload",
               "loaded resource handle is invalid");

  auto* resource{slots_.Get(handle)};
  COMET_ASSERT(resource != nullptr, "ResourceHandler::Unload",
               "loaded resource is null");

  if (defaults_.IsDefault(resource->id)) {
    return;
  }

  slots_.Release(handle, [this](T* released_resource) {
    QueueForDeletion(released_resource);
  });
}

template <typename Tag, typename T>
inline typename ResourceHandler<Tag, T>::LoadedHandle
ResourceHandler<Tag, T>::RegisterDefaultResource(T* resource) {
  COMET_ASSERT(resource != nullptr, "ResourceHandler::RegisterDefaultResource",
               "default resource is null");
  COMET_ASSERT(resource->id != kInvalidRawResourceId,
               "ResourceHandler::RegisterDefaultResource",
               "default resource id is invalid");

  defaults_.Set(resource);

  const auto handle{slots_.RegisterImmortal(Id{resource->id}, resource)};
  COMET_ASSERT(handle, "ResourceHandler::RegisterDefaultResource",
               "default resource registration failed", "resource_id",
               resource->id);

  return handle;
}

template <typename Tag, typename T>
template <typename Func>
inline decltype(auto) ResourceHandler<Tag, T>::WithLoaded(LoadedHandle handle,
                                                          Func&& fn) {
  COMET_ASSERT(handle, "ResourceHandler::WithLoaded",
               "loaded resource handle is invalid");

  auto* resource{Get(handle)};
  COMET_ASSERT(resource != nullptr, "ResourceHandler::WithLoaded",
               "loaded resource is null");

  return std::invoke(std::forward<Func>(fn), resource);
}

template <typename Tag, typename T>
template <typename Func>
inline decltype(auto) ResourceHandler<Tag, T>::WithLoaded(LoadedHandle handle,
                                                          Func&& fn) const {
  COMET_ASSERT(handle, "ResourceHandler::WithLoaded",
               "loaded resource handle is invalid");

  const auto* resource{Get(handle)};
  COMET_ASSERT(resource != nullptr, "ResourceHandler::WithLoaded",
               "loaded resource is null");

  return std::invoke(std::forward<Func>(fn), resource);
}

template <typename Tag, typename T>
template <typename Func>
inline bool ResourceHandler<Tag, T>::WithTemporaryLoad(Id id, Func&& fn) {
  const auto handle{Load(id, ResourceLifeSpan::Manual)};

  if (!handle) {
    return false;
  }

  internal::LoadedResourceScope<ResourceHandler<Tag, T>> scope{*this, handle};

  auto* resource{Get(handle)};
  COMET_ASSERT(resource != nullptr, "ResourceHandler::WithTemporaryLoad",
               "loaded resource is null", "resource_id", id.GetValue());

  std::invoke(std::forward<Func>(fn), resource);
  return true;
}

template <typename Tag, typename T>
inline void ResourceHandler<Tag, T>::ReleaseManagedResources() {
  slots_.ReleaseAll(ResourceLifeSpan::Manual, [this](T* released_resource) {
    QueueForDeletion(released_resource);
  });

  slots_.ReleaseAll(ResourceLifeSpan::Scene, [this](T* released_resource) {
    QueueForDeletion(released_resource);
  });

  slots_.ReleaseAll(ResourceLifeSpan::Global, [this](T* released_resource) {
    QueueForDeletion(released_resource);
  });
}

template <typename Tag, typename T>
inline T* ResourceHandler<Tag, T>::LoadInternal(Id id,
                                                ResourceLifeSpan life_span) {
  COMET_PROFILE("ResourceHandler::LoadInternal");

  ResourceFile file{};
  file.descr = Array<u8>{byte_allocator_};
  file.data = Array<u8>{byte_allocator_};

  if (!LoadResourceFile(
          internal::GenerateResourceAbsPath(root_path_, id.GetValue()), file)) {
    COMET_LOG_ERROR(LoggerType::Resource, "ResourceHandler::LoadInternal",
                    "resource file load failed", "resource_id", id,
                    "resource_label", COMET_STRING_ID_LABEL(id.GetValue()));
    return nullptr;
  }

  if (file.resource_type_id != T::kResourceTypeId) {
    COMET_LOG_ERROR(LoggerType::Resource, "ResourceHandler::LoadInternal",
                    "unexpected resource type", "resource_id", id,
                    "expected_type", T::kResourceTypeId, "actual_type",
                    file.resource_type_id);
    return nullptr;
  }

  auto* resource{resource_allocator_.AllocateOneAndPopulate<T>()};
  COMET_ASSERT(resource != nullptr, "ResourceHandler::LoadInternal",
               "resource allocation failed", "resource_id", id);

  Unpack(file, life_span, resource);
  if (resource->id != id.GetValue() ||
      resource->type_id != T::kResourceTypeId) {
    COMET_LOG_ERROR(LoggerType::Resource, "ResourceHandler::LoadInternal",
                    "invalid resource payload", "resource_id", id);
    resource->~T();
    resource_allocator_.Deallocate(resource);
    return nullptr;
  }
  return resource;
}

template <typename Tag, typename T>
inline void ResourceHandler<Tag, T>::QueueForDeletion(T* resource) {
  if (resource == nullptr || defaults_.IsDefault(resource->id)) {
    return;
  }

  fiber::FiberLockGuard lock{deleted_resources_mutex_};
  deleted_resources_.Add(resource);
}

template <typename Tag, typename T>
inline void ResourceHandler<Tag, T>::DestroyDeleted() {
  fiber::FiberLockGuard lock{deleted_resources_mutex_};

  for (auto* resource : deleted_resources_) {
    COMET_ASSERT(resource != nullptr, "ResourceHandler::DestroyDeleted",
                 "deleted resource is null");

    resource->~T();
    resource_allocator_.Deallocate(resource);
  }

  deleted_resources_.Clear();
}

template <typename Tag, typename T>
inline memory::Allocator* ResourceHandler<Tag, T>::ResolveAllocator(
    memory::Allocator* default_allocator, ResourceLifeSpan life_span) const {
  switch (life_span) {
    case ResourceLifeSpan::Scene:
      return life_span_allocators_.scene;

    case ResourceLifeSpan::Global:
      return life_span_allocators_.global;

    case ResourceLifeSpan::Manual:
      return default_allocator;

    case ResourceLifeSpan::Immortal:
      return life_span_allocators_.immortal;

    default:
      COMET_ASSERT(false, "ResourceHandler::ResolveAllocator",
                   "resource life span is unsupported", "life_span",
                   GetResourceLifeSpanLabel(life_span), "life_span_value",
                   ToUnderlying(life_span));
      return nullptr;
  }
}

template <typename Tag, typename T>
inline void ResourceHandler<Tag, T>::OnEvent(const event::Event& event) {
  const auto& event_type{event.GetType()};

  if (event_type == scene::SceneUnloadedEvent::kStaticType_) {
    slots_.ReleaseAll(ResourceLifeSpan::Scene, [this](T* released_resource) {
      QueueForDeletion(released_resource);
    });
  } else if (event_type == frame::NewFrameEvent::kStaticType_) {
    DestroyDeleted();
  }
}

template <typename Tag, typename T>
inline void ResourceHandler<Tag, T>::RegisterEvents() {
  auto& event_manager{event::EventManager::Get()};
  const auto event_function{
      [this](const event::Event& event) { OnEvent(event); }};

  scene_unloaded_listener_id_ = event_manager.Register(
      event_function, scene::SceneUnloadedEvent::kStaticType_);
  COMET_ASSERT(scene_unloaded_listener_id_ != event::kInvalidEventListenerId,
               "ResourceHandler::RegisterEvents",
               "scene unloaded listener registration failed");

  new_frame_listener_id_ = event_manager.Register(
      event_function, frame::NewFrameEvent::kStaticType_);
  COMET_ASSERT(new_frame_listener_id_ != event::kInvalidEventListenerId,
               "ResourceHandler::RegisterEvents",
               "new frame listener registration failed");
}

template <typename Tag, typename T>
inline void ResourceHandler<Tag, T>::UnregisterEvents() {
  auto& event_manager{event::EventManager::Get()};

  if (scene_unloaded_listener_id_ != event::kInvalidEventListenerId) {
    event_manager.Unregister(scene_unloaded_listener_id_);
    scene_unloaded_listener_id_ = event::kInvalidEventListenerId;
  }

  if (new_frame_listener_id_ != event::kInvalidEventListenerId) {
    event_manager.Unregister(new_frame_listener_id_);
    new_frame_listener_id_ = event::kInvalidEventListenerId;
  }
}
}  // namespace resource
}  // namespace comet

#endif  // COMET_RUNTIME_RESOURCE_RESOURCE_HANDLER_H_
