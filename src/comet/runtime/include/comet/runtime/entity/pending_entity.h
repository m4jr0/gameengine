// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_ENTITY_PENDING_ENTITY_H_
#define COMET_RUNTIME_ENTITY_PENDING_ENTITY_H_

#include "comet/core/container/array.h"
#include "comet/core/container/ordered_set.h"
#include "comet/core/essentials.h"
#include "comet/runtime/entity/component.h"
#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/memory/allocator/stack_allocator.h"

namespace comet {
namespace entity {
namespace internal {
using EntityPendingAllocator = memory::FiberStackAllocator;

enum class ComponentKind { Unknown = 0, Component, Parent };

struct AddedComponent {
  ComponentKind kind{};
  ComponentDescr descr{};
};

struct DiscardedComponent {
  ComponentDescr descr{};
  DiscardedComponent* next{nullptr};
};

// Parent tags are invisible to archetype iteration until publication.
// These links live in the same pending arena as the added components.
struct PendingChild {
  EntityId id{kInvalidEntityId};
  PendingChild* next{nullptr};
};

struct PendingEntity {
  PendingChild* children{nullptr};
  DiscardedComponent* discarded{nullptr};
  EntityId id{kInvalidEntityId};
  bool is_destroyed{false};
  Array<AddedComponent> added_cmps{};
  OrderedSet<EntityId> removed_cmps{};
};
}  // namespace internal
}  // namespace entity
}  // namespace comet

#endif  // COMET_RUNTIME_ENTITY_PENDING_ENTITY_H_
