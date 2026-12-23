// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_COMET_ENTITY_COMPONENT_H_
#define COMET_COMET_ENTITY_COMPONENT_H_

#include "comet/core/essentials.h"
#include "comet/core/hash/hash.h"
#include "comet/core/memory/memory.h"
#include "comet/core/type_trait.h"
#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/memory/memory_tag.h"

namespace comet {
namespace entity {
template <typename ComponentType>
struct is_component {
  static constexpr auto value{
      is_trivially_copyable_v<decay_t<ComponentType>>};
};

template <class ComponentType>
constexpr bool is_component_v{is_component<ComponentType>::value};

template <typename ComponentType>
constexpr void CheckComponent() {
  static_assert(is_component_v<ComponentType>,
                "ComponentType must be trivially copyable");
}

// Shared by the pending descriptor and its registered archetype metadata.
// Release runs under the snapshot lock and must not re-enter the ECS.
struct ComponentLifecycle {
  void (*release)(EntityId, void*, bool);
  bool (*same_handle)(const void*, const void*);
};

struct ComponentTypeDescr {
  EntityId id{kInvalidEntityId};
  usize size{0};
  memory::Alignment align{0};
  const ComponentLifecycle* lifecycle{nullptr};
};

HashValue GenerateHash(const ComponentTypeDescr& descr);

struct ComponentTypeDescrHashLogic {
  using Value = ComponentTypeDescr;
  using Hashable = ComponentTypeDescr;

  static const Hashable& GetHashable(const Value& value);
  static HashValue Hash(const Hashable& hashable);
  static bool AreEqual(const Hashable& a, const Hashable& b);
};

class ComponentIdGenerator {
 protected:
  inline static EntityId GenerateId() {
    COMET_ASSERT(component_id_counter_ < kMaxComponentId - 1,
                 "ComponentIdGenerator::GenerateId",
                 "max component count reached");

    return Tag(EntityIdTag::Component, component_id_counter_++);
  }

 private:
  inline static u8 component_id_counter_{0};
};

template <typename ComponentType>
class ComponentTypeDescrGetter : public ComponentIdGenerator {
 public:
  static const ComponentTypeDescr& Get() {
    if (is_descr_generated) {
      return descr_;
    }

    descr_.id = GenerateId();
    descr_.size = sizeof(ComponentType);
    descr_.align = alignof(ComponentType);
    is_descr_generated = true;
    return descr_;
  }

  // Configure during initialization, before queuing writes of this type.
  static void RegisterLifecycle(const ComponentLifecycle& lifecycle) {
    (void)Get();
    descr_.lifecycle = &lifecycle;
  }

 private:
  inline static ComponentTypeDescr descr_{};
  inline static auto is_descr_generated{false};
};

template <typename T, void (*Release)(EntityId, T&, bool), auto HandleMember>
void RegisterComponentCleanup() {
  CheckComponent<T>();
  static constexpr ComponentLifecycle lifecycle{
      [](EntityId id, void* value, bool published) {
        Release(id, *static_cast<T*>(value), published);
      },
      [](const void* a, const void* b) {
        return static_cast<const T*>(a)->*HandleMember ==
               static_cast<const T*>(b)->*HandleMember;
      }};
  ComponentTypeDescrGetter<T>::RegisterLifecycle(lifecycle);
}

// A newly acquired reference must be retired independently even if its
// handle equals the current one. The queue consumes the source on enqueue.
template <typename T>
struct ComponentTransfer {
  T& value;
};

template <typename T>
[[nodiscard]] ComponentTransfer<T> TransferComponent(T& value) {
  return {value};
}

struct ComponentDescr {
  ComponentTypeDescr type_descr{};
  u8* data{nullptr};
  bool acquired{false};
};
}  // namespace entity
}  // namespace comet

#endif  // COMET_COMET_ENTITY_COMPONENT_H_
