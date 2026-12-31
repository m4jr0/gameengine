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
EntityScopeId EntityManager::OpenScope(usize capacity) {
  fiber::FiberSharedLockGuard lock{
      entity_id_mutex_, fiber::FiberSharedLockType::Exclusive};
  u32 index{0};
  while (index < scopes_.GetSize() &&
         (scopes_[index].open || !scopes_[index].members.IsEmpty())) {
    ++index;
  }

  if (index == scopes_.GetSize()) scopes_.EmplaceLast();
  auto& scope{scopes_[index]};
  scope.members = Array<EntityId>{memberships_.GetAllocator()};
  if (capacity != 0) scope.members.Reserve(capacity);
  scope.generation = ++scope_generation_;
  scope.open = true;
  return {index, scope.generation};
}

bool EntityManager::IsOpen(EntityScopeId scope) const {
  return scope.index < scopes_.GetSize() &&
         scopes_[scope.index].open &&
         scopes_[scope.index].generation == scope.generation;
}

const EntityManager::Membership* EntityManager::FindMembership(
    EntityId id) const {
  if (IsTaggedEntityId(id) || !entity_id_handler_.IsAlive(GetGid(id))) {
    return nullptr;
  }

  const auto& member{memberships_[gid::GetIndex(GetGid(id))]};
  return member.live ? &member : nullptr;
}

bool EntityManager::Owns(EntityScopeId scope, EntityId id) const {
  fiber::FiberSharedLockGuard lock{
      entity_id_mutex_, fiber::FiberSharedLockType::Shared};
  const auto* member{FindMembership(id)};
  return member &&
         !member->retiring &&
         IsOpen(scope) &&
         member->scope == scope.index;
}

bool EntityManager::CanParent(EntityId child, EntityId parent) const {
  fiber::FiberSharedLockGuard lock{
      entity_id_mutex_, fiber::FiberSharedLockType::Shared};
  const auto* a{FindMembership(child)};
  const auto* b{FindMembership(parent)};
  return child != parent &&
         a &&
         b &&
         !a->retiring &&
         !b->retiring &&
         a->scope == b->scope;
}

EntityId EntityManager::Generate(EntityScopeId scope) {
  fiber::FiberLockGuard pending{pending_mutex_};
  fiber::FiberSharedLockGuard lock{
      entity_id_mutex_, fiber::FiberSharedLockType::Exclusive};
  return IsOpen(scope) ? GenerateUnlocked(scope.index) : kInvalidEntityId;
}

EntityId EntityManager::GenerateInScopeOf(EntityId owner) {
  fiber::FiberLockGuard pending{pending_mutex_};
  fiber::FiberSharedLockGuard lock{
      entity_id_mutex_, fiber::FiberSharedLockType::Exclusive};
  const auto* member{FindMembership(owner)};
  if (!member || member->retiring) return kInvalidEntityId;
  return GenerateUnlocked(member->scope);
}

EntityId EntityManager::GenerateUnlocked(u32 scope) {
  const auto id{entity_id_handler_.Generate()};
  const auto slot{gid::GetIndex(id)};
  if (slot == memberships_.GetSize()) memberships_.EmplaceLast();
  auto& member{memberships_[slot]};
  member.live = true;
  member.scope = scope;
  if (scope != kU32Max) {
    auto& members{scopes_[scope].members};
    member.index = static_cast<u32>(members.GetSize());
    members.PushLast(static_cast<EntityId>(id));
  }

  GetOrCreatePendingEntity(id);
  return id;
}

bool EntityManager::CloseScope(EntityScopeId scope) {
  fiber::FiberLockGuard pending{pending_mutex_};
  fiber::FiberSharedLockGuard lock{
      entity_id_mutex_, fiber::FiberSharedLockType::Exclusive};
  if (!IsOpen(scope)) return false;
  auto& owner{scopes_[scope.index]};
  owner.open = false;

  // Every descendant belongs to this scope. One dense pass also covers
  // pending spawns whose parent links have not reached an archetype yet.
  for (usize i{owner.members.GetSize()}; i > 0; --i) {
    QueueDestruction(owner.members[i - 1]);
  }
  if (owner.members.IsEmpty()) owner.members.Release();
  return true;
}

void EntityManager::RetireMembership(EntityId id) {
  auto& member{memberships_[gid::GetIndex(GetGid(id))]};
  if (member.scope != kU32Max) {
    auto& scope{scopes_[member.scope]};
    auto& members{scope.members};
    const auto last{members.GetLast()};
    members[member.index] = last;
    memberships_[gid::GetIndex(GetGid(last))].index = member.index;
    members.PopLast();
    if (!scope.open && members.IsEmpty()) members.Release();
  }
  member = {};
}
}  // namespace entity
}  // namespace comet
