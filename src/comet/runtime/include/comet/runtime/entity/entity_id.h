// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_ENTITY_ENTITY_ID_H_
#define COMET_RUNTIME_ENTITY_ENTITY_ID_H_

#include "comet/core/essentials.h"
#include "comet/core/id/gid.h"
#include "comet/core/id/gid_pool.h"

namespace comet {
namespace entity {
using EntityId = u64;
constexpr auto kInvalidEntityId{static_cast<EntityId>(-1)};
constexpr auto kMaxEntityComponentCount{10};

constexpr auto kMaxComponentId{static_cast<u8>(-1) + 1};

// A lifetime shared by entities, independent of their transform hierarchy.
// Reopening a slot gives it a new generation.
struct EntityScopeId {
  u32 index{kU32Max};
  u32 generation{0};
  bool operator==(const EntityScopeId&) const = default;
};

enum EntityIdTag : u32 {
  None = 0,
  Component = static_cast<u32>(1) << 31,
  Child = static_cast<u32>(1) << 30
};

gid::Gid GetGid(EntityId id);

EntityId Tag(EntityIdTag tag, EntityId id);
EntityId Untag(EntityId id);

bool IsTaggedEntityId(EntityId id);
bool IsParentTag(EntityId id);

EntityIdTag GetEntityIdTag(EntityId id);
EntityId GetTaggedEntityIdValue(EntityId id);
}  // namespace entity
}  // namespace comet

#endif  // COMET_RUNTIME_ENTITY_ENTITY_ID_H_
