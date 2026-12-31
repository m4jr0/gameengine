// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/entity/entity_manager.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/array.h"
#include "comet/core/fiber/fiber_primitive.h"
#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/entity/pending_entity.h"

namespace comet {
namespace entity {
EntityId EntityManager::Generate() {
  fiber::FiberLockGuard pending{pending_mutex_};
  fiber::FiberSharedLockGuard lock{entity_id_mutex_,
                                   fiber::FiberSharedLockType::Exclusive};
  return GenerateUnlocked(kU32Max);
}

bool EntityManager::QueueDestruction(EntityId id) {
  auto& membership{memberships_[gid::GetIndex(GetGid(id))]};
  if (membership.retiring) return false;
  membership.retiring = true;

  auto& entity{GetOrCreatePendingEntity(id)};
  entity.is_destroyed = true;
  for (const auto& added : entity.added_cmps)
    DiscardPendingComponent(&entity, added.descr);
  entity.added_cmps.Release();
  entity.removed_cmps.Release();
  return true;
}

void EntityManager::Destroy(EntityId entity_id) {
  ReadSnapshot("EntityManager::Destroy", [&] {
    fiber::FiberLockGuard pending{pending_mutex_};
    fiber::FiberSharedLockGuard lock{entity_id_mutex_,
                                     fiber::FiberSharedLockType::Exclusive};
    if (!FindMembership(entity_id) || !QueueDestruction(entity_id)) return;

    // Walk both published and newly attached descendants. Mark on enqueue
    // so duplicate edges cannot retire the same component twice.
    Array<EntityId> stack{GetWritePendingAllocator()};
    auto& changes{GetWritePendingEntities()};
    auto parent{entity_id};
    for (;;) {
      const auto enqueue{[&](EntityId child) {
        if (QueueDestruction(child)) stack.PushLast(child);
      }};
      const auto tag{Tag(EntityIdTag::Child, parent)};
      ForEachChildIdUnlocked<>([&](EntityId child) {
        if (!HasPendingComponentRemoval(changes.TryGet(child), tag)) {
          enqueue(child);
        }
      }, parent);

      // A pending edge may have been cancelled before the parent died.
      for (auto* link{changes.Get(parent).children}; link; link = link->next) {
        if (HasPendingComponentAdd(changes.TryGet(link->id), tag)) {
          enqueue(link->id);
        }
      }
      if (stack.IsEmpty()) break;
      parent = stack.TakeLast();
    }
  });
}

void EntityManager::RemoveComponents(EntityId entity_id,
                                     const Array<EntityId>& component_ids) {
  COMET_ASSERT(entity_id != kInvalidEntityId, "EntityManager::RemoveComponents",
               "invalid entity id");

  fiber::FiberLockGuard lock{pending_mutex_};
  auto& entity{GetOrCreatePendingEntity(entity_id)};

  COMET_ASSERT(!entity.is_destroyed, "EntityManager::RemoveComponents",
               "entity scheduled for destruction", "entity_id", entity_id);

  DeferRemovingComponents(&entity, component_ids);
}

bool EntityManager::AddParent(EntityId entity_id, EntityId parent_id) {
  COMET_ASSERT(entity_id != kInvalidEntityId, "EntityManager::AddParent",
               "invalid entity id");
  COMET_ASSERT(parent_id != kInvalidEntityId, "EntityManager::AddParent",
               "invalid parent id");
  COMET_ASSERT(entity_id != parent_id, "EntityManager::AddParent",
               "entity cannot parent itself", "entity_id", entity_id,
               "parent_id", parent_id);

  fiber::FiberLockGuard lock{pending_mutex_};

  if (!CanParent(entity_id, parent_id)) return false;
  auto& entity{GetOrCreatePendingEntity(entity_id)};
  COMET_ASSERT(!entity.is_destroyed, "EntityManager::AddParent",
               "entity scheduled for destruction", "entity_id", entity_id);

  DeferAddingParent(&entity, parent_id);
  return true;
}
}  // namespace entity
}  // namespace comet
