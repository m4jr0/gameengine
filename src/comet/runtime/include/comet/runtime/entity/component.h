// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_COMET_ENTITY_COMPONENT_H_
#define COMET_COMET_ENTITY_COMPONENT_H_

#include "comet/core/essentials.h"
#include "comet/core/hash/hash.h"
#include "comet/core/memory/memory.h"
#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/memory/memory_tag.h"

namespace comet {
namespace entity {
template <typename ComponentType>
struct is_component {
  static constexpr auto value{
      std::is_trivially_copyable_v<std::decay_t<ComponentType>>};
};

template <class ComponentType>
constexpr bool is_component_v{is_component<ComponentType>::value};

template <typename ComponentType>
constexpr void CheckComponent() {
  static_assert(is_component_v<ComponentType>,
                "ComponentType must be trivially copyable");
}

struct ComponentTypeDescr {
  EntityId id{kInvalidEntityId};
  usize size{0};
  memory::Alignment align{0};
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

 private:
  inline static ComponentTypeDescr descr_{};
  inline static auto is_descr_generated{false};
};

// Register before structural writes begin. Cleanup runs during Flush under
// the snapshot lock and must never call back into the ECS. A replacement
// retaining the same handle transfers the existing ownership.
using ComponentCleanup = void (*)(EntityId, void*, const void*, bool);
inline ComponentCleanup component_cleanups[kMaxComponentId]{};
using SameOwner = bool (*)(const void*, const void*);
inline SameOwner same_owners[kMaxComponentId]{};

template <typename T, void (*Release)(EntityId, T&, const T*, bool),
          auto HandleMember>
void RegisterComponentCleanup() {
  const auto id{ComponentTypeDescrGetter<T>::Get().id};
  same_owners[Untag(id)] = [](const void* a, const void* b) {
    return static_cast<const T*>(a)->*HandleMember ==
           static_cast<const T*>(b)->*HandleMember;
  };
  component_cleanups[Untag(id)] = [](EntityId entity, void* value,
                                    const void* next, bool published) {
    Release(entity, *static_cast<T*>(value), static_cast<const T*>(next),
            published);
  };
}

inline ComponentCleanup GetComponentCleanup(EntityId id) {
  return GetEntityIdTag(id) == EntityIdTag::Component &&
                 Untag(id) < kMaxComponentId
             ? component_cleanups[Untag(id)]
             : nullptr;
}

struct ComponentDescr {
  ComponentTypeDescr type_descr{};
  u8* data{nullptr};
};
}  // namespace entity
}  // namespace comet

#endif  // COMET_COMET_ENTITY_COMPONENT_H_
