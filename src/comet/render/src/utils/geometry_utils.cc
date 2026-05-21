// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_render_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/render/utils/geometry_utils.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/math_scalar.h"
#include "comet/core/math/numeric_utils.h"
#include "comet/core/math/plane.h"
#include "comet/data/render/texture.h"

namespace comet {
namespace render {
void GenerateGeometry(const math::Aabb& aabb,
                      Array<geometry::SkinnedVertex>& vertices,
                      Array<geometry::Index>& indices, bool is_visible) {
  COMET_ASSERT(
      vertices.GetSize() == 0, "rendering_geometry_utils::GenerateGeometry",
      "aabb vertex array is not empty", "vertex_count", vertices.GetSize());
  COMET_ASSERT(
      indices.GetSize() == 0, "rendering_geometry_utils::GenerateGeometry",
      "aabb index array is not empty", "index_count", indices.GetSize());

  const math::Vec3 extents{aabb.extents[0], aabb.extents[1], aabb.extents[2]};

  vertices.Reserve(8);

  geometry::SkinnedVertex vertex{};
  vertex.color = math::Vec4{is_visible ? kColorGreenRgb : kColorRedRgb, 1.0f};

  constexpr auto kTopRightFarIndex{0};
  vertex.position = aabb.center + math::Vec3(extents.x, extents.y, -extents.z);
  vertices.PushLast(vertex);

  constexpr auto kTopRightNearIndex{1};
  vertex.position = aabb.center + math::Vec3(extents.x, extents.y, extents.z);
  vertices.PushLast(vertex);

  constexpr auto kTopLeftFarIndex{2};
  vertex.position = aabb.center + math::Vec3(-extents.x, extents.y, -extents.z);
  vertices.PushLast(vertex);

  constexpr auto kTopLeftNearIndex{3};
  vertex.position = aabb.center + math::Vec3(-extents.x, extents.y, extents.z);
  vertices.PushLast(vertex);

  constexpr auto kBottomRightFarIndex{4};
  vertex.position = aabb.center + math::Vec3(extents.x, -extents.y, -extents.z);
  vertices.PushLast(vertex);

  constexpr auto kBottomRightNearIndex{5};
  vertex.position = aabb.center + math::Vec3(extents.x, -extents.y, extents.z);
  vertices.PushLast(vertex);

  constexpr auto kBottomLeftFarIndex{6};
  vertex.position =
      aabb.center + math::Vec3(-extents.x, -extents.y, -extents.z);
  vertices.PushLast(vertex);

  constexpr auto kBottomLeftNearIndex{7};
  vertex.position = aabb.center + math::Vec3(-extents.x, -extents.y, extents.z);
  vertices.PushLast(vertex);

  indices.Reserve(36);
  indices.PushLast(kTopRightFarIndex);
  indices.PushLast(kTopRightNearIndex);
  indices.PushLast(kTopLeftNearIndex);

  indices.PushLast(kTopRightFarIndex);
  indices.PushLast(kTopLeftNearIndex);
  indices.PushLast(kTopLeftFarIndex);

  indices.PushLast(kTopRightFarIndex);
  indices.PushLast(kBottomRightNearIndex);
  indices.PushLast(kTopRightNearIndex);

  indices.PushLast(kTopRightFarIndex);
  indices.PushLast(kBottomRightFarIndex);
  indices.PushLast(kBottomRightNearIndex);

  indices.PushLast(kBottomRightFarIndex);
  indices.PushLast(kBottomRightNearIndex);
  indices.PushLast(kBottomLeftFarIndex);

  indices.PushLast(kBottomLeftFarIndex);
  indices.PushLast(kBottomRightNearIndex);
  indices.PushLast(kBottomLeftNearIndex);

  indices.PushLast(kTopLeftNearIndex);
  indices.PushLast(kBottomLeftNearIndex);
  indices.PushLast(kBottomLeftFarIndex);

  indices.PushLast(kTopLeftNearIndex);
  indices.PushLast(kBottomLeftFarIndex);
  indices.PushLast(kTopLeftFarIndex);

  indices.PushLast(kTopRightFarIndex);
  indices.PushLast(kBottomRightFarIndex);
  indices.PushLast(kTopLeftFarIndex);

  indices.PushLast(kTopLeftFarIndex);
  indices.PushLast(kBottomRightFarIndex);
  indices.PushLast(kBottomLeftFarIndex);

  indices.PushLast(kTopLeftNearIndex);
  indices.PushLast(kTopRightNearIndex);
  indices.PushLast(kBottomRightNearIndex);

  indices.PushLast(kTopLeftNearIndex);
  indices.PushLast(kBottomRightNearIndex);
  indices.PushLast(kBottomLeftNearIndex);
}

void GenerateGeometry(const Frustum& frustum,
                      Array<geometry::SkinnedVertex>& vertices,
                      Array<geometry::Index>& indices) {
  COMET_ASSERT(
      vertices.GetSize() == 0, "rendering_geometry_utils::GenerateGeometry",
      "frustum vertex array is not empty", "vertex_count", vertices.GetSize());
  COMET_ASSERT(
      indices.GetSize() == 0, "rendering_geometry_utils::GenerateGeometry",
      "frustum index array is not empty", "index_count", indices.GetSize());

  const auto& top_face{frustum.GetTop()};
  const auto& bottom_face{frustum.GetBottom()};
  const auto& left_face{frustum.GetLeft()};
  const auto& right_face{frustum.GetRight()};
  const auto& near_face{frustum.GetNear()};
  const auto& far_face{frustum.GetFar()};

  vertices.Reserve(8);

  geometry::SkinnedVertex vertex{};
  vertex.color = math::Vec4{kColorBlackRgb, 1.0f};
  [[maybe_unused]] auto is_intersection{false};

  constexpr auto kTopRightFarIndex{0};

  is_intersection =
      math::Intersect(top_face, far_face, right_face, vertex.position);
  COMET_ASSERT(is_intersection, "rendering_geometry_utils::GenerateGeometry",
               "top far right frustum planes do not intersect");

  vertices.PushLast(vertex);

  constexpr auto kTopRightNearIndex{1};

  is_intersection =
      math::Intersect(top_face, near_face, right_face, vertex.position);
  COMET_ASSERT(is_intersection, "rendering_geometry_utils::GenerateGeometry",
               "top near right frustum planes do not intersect");

  vertices.PushLast(vertex);

  constexpr auto kTopLeftFarIndex{2};

  is_intersection =
      math::Intersect(top_face, far_face, left_face, vertex.position);
  COMET_ASSERT(is_intersection, "rendering_geometry_utils::GenerateGeometry",
               "top far left frustum planes do not intersect");

  vertices.PushLast(vertex);

  constexpr auto kTopLeftNearIndex{3};

  is_intersection =
      math::Intersect(top_face, near_face, left_face, vertex.position);
  COMET_ASSERT(is_intersection, "rendering_geometry_utils::GenerateGeometry",
               "top near left frustum planes do not intersect");

  vertices.PushLast(vertex);

  constexpr auto kBottomRightFarIndex{4};

  is_intersection =
      math::Intersect(bottom_face, far_face, right_face, vertex.position);
  COMET_ASSERT(is_intersection, "rendering_geometry_utils::GenerateGeometry",
               "bottom far right frustum planes do not intersect");

  vertices.PushLast(vertex);

  constexpr auto kBottomRightNearIndex{5};

  is_intersection =
      math::Intersect(bottom_face, near_face, right_face, vertex.position);
  COMET_ASSERT(is_intersection, "rendering_geometry_utils::GenerateGeometry",
               "bottom near right frustum planes do not intersect");

  vertices.PushLast(vertex);

  constexpr auto kBottomLeftFarIndex{6};

  is_intersection =
      math::Intersect(bottom_face, far_face, left_face, vertex.position);
  COMET_ASSERT(is_intersection, "rendering_geometry_utils::GenerateGeometry",
               "bottom far left frustum planes do not intersect");

  vertices.PushLast(vertex);

  constexpr auto kBottomLeftNearIndex{7};

  is_intersection =
      math::Intersect(bottom_face, near_face, left_face, vertex.position);
  COMET_ASSERT(is_intersection, "rendering_geometry_utils::GenerateGeometry",
               "bottom near left frustum planes do not intersect");
  vertices.PushLast(vertex);

  indices.Reserve(36);
  indices.PushLast(kTopRightFarIndex);
  indices.PushLast(kTopRightNearIndex);
  indices.PushLast(kTopLeftNearIndex);

  indices.PushLast(kTopRightFarIndex);
  indices.PushLast(kTopLeftNearIndex);
  indices.PushLast(kTopLeftFarIndex);

  indices.PushLast(kTopRightFarIndex);
  indices.PushLast(kBottomRightNearIndex);
  indices.PushLast(kTopRightNearIndex);

  indices.PushLast(kTopRightFarIndex);
  indices.PushLast(kBottomRightFarIndex);
  indices.PushLast(kBottomRightNearIndex);

  indices.PushLast(kBottomRightFarIndex);
  indices.PushLast(kBottomRightNearIndex);
  indices.PushLast(kBottomLeftFarIndex);

  indices.PushLast(kBottomLeftFarIndex);
  indices.PushLast(kBottomRightNearIndex);
  indices.PushLast(kBottomLeftNearIndex);

  indices.PushLast(kTopLeftNearIndex);
  indices.PushLast(kBottomLeftNearIndex);
  indices.PushLast(kBottomLeftFarIndex);

  indices.PushLast(kTopLeftNearIndex);
  indices.PushLast(kBottomLeftFarIndex);
  indices.PushLast(kTopLeftFarIndex);

  indices.PushLast(kTopRightFarIndex);
  indices.PushLast(kBottomRightFarIndex);
  indices.PushLast(kTopLeftFarIndex);

  indices.PushLast(kTopLeftFarIndex);
  indices.PushLast(kBottomRightFarIndex);
  indices.PushLast(kBottomLeftFarIndex);

  indices.PushLast(kTopLeftNearIndex);
  indices.PushLast(kTopRightNearIndex);
  indices.PushLast(kBottomRightNearIndex);

  indices.PushLast(kTopLeftNearIndex);
  indices.PushLast(kBottomRightNearIndex);
  indices.PushLast(kBottomLeftNearIndex);
}
}  // namespace render
}  // namespace comet
