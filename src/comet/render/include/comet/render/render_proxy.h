// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_RENDER_PROXY_H_
#define COMET_RENDER_RENDER_PROXY_H_

#include "comet/core/container/array.h"
#include "comet/core/essentials.h"
#include "comet/core/math/matrix.h"
#include "comet/core/math/vector.h"
#include "comet/data/geometry/mesh.h"
#include "comet/data/resource/material/material_resource.h"
#include "comet/runtime/entity/entity_id.h"
#include "comet/runtime/geometry/mesh.h"

namespace comet {
namespace render {
using RenderProxyId = u32;
constexpr auto kInvalidRenderProxyId{static_cast<RenderProxyId>(-1)};

using BatchId = u32;
constexpr auto kInvalidBatchId{static_cast<BatchId>(-1)};

using SkinningOffset = u32;
constexpr auto kInvalidSkinningOffset{static_cast<SkinningOffset>(-1)};

struct RenderProxy {
  RenderProxyId id{kInvalidRenderProxyId};
  entity::EntityId entity_id{entity::kInvalidEntityId};
  entity::EntityId model_entity_id{entity::kInvalidEntityId};
  geometry::MeshHandle mesh_handle{};
};

struct RenderProxyModelBindings {
  Array<RenderProxyId> proxy_ids{};
};

struct RenderBatchEntry {
  using SortKey = u64;
  static constexpr auto kInvalidSortKey{static_cast<SortKey>(-1)};

  SortKey sort_key{kInvalidSortKey};
  RenderProxyId proxy_id{kInvalidRenderProxyId};
};

struct RenderIndirectBatch {
  u32 offset{0};
  u32 count{0};
  RenderProxyId proxy_id{kInvalidRenderProxyId};
};

struct RenderBatchGroup {
  u32 offset{0};
  u32 count{0};
};

struct GpuRenderProxyLocalData {
  math::Vec4 local_center{.0f};
  math::Vec4 local_max_extents{.0f};
  math::Mat4 transform{1.0f};
  SkinningOffset skinning_offset{kInvalidSkinningOffset};
  SkinningOffset padding[3]{};
};

struct GpuRenderProxyInstance {
  RenderProxyId proxy_id{kInvalidRenderProxyId};
  BatchId batch_id{kInvalidBatchId};
};

#ifdef COMET_DEBUG_RENDERING
struct GpuDebugData {
  u32 visible_count{0};
};

struct GpuDebugAabb {
  math::Vec4 min_extents{.0f};
  math::Vec4 max_extents{.0f};
};
#endif  // COMET_DEBUG_RENDERING

enum class RenderProxyDirtyFlag : u8 {
  None = 0x0,
  LocalData = 0x1,
  Skinning = 0x2,
  Added = 0x4,
  Removed = 0x8,
};

struct RenderProxyRecord {
  bool is_alive{false};
  bool is_dirty{false};
  RenderProxyDirtyFlag dirty_flags{RenderProxyDirtyFlag::None};
  geometry::MeshType mesh_type{geometry::MeshType::Unknown};

  RenderProxy proxy{};
  GpuRenderProxyLocalData local_data{};

  resource::MaterialResourceId material_resource_id{};
};
}  // namespace render
}  // namespace comet

#endif  // COMET_RENDER_RENDER_PROXY_H_
