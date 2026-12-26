// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "tests_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/animation/component/animation_component.h"
#include "comet/runtime/geometry/component/mesh_component.h"
#include "comet/runtime/geometry/component/model_component.h"
#include "comet/runtime/geometry/component/skeleton_component.h"
#include "comet/runtime/transform/component/transform_component.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/reflection/reflection.h"
#include "comet/runtime/entity/component.h"

namespace comet {
namespace comettests {
namespace {
template <typename Component, typename... Properties>
void CheckComponentProperties(const Properties&... expected) {
  static_assert(entity::is_component_v<Component>);
  static_assert(std::is_aggregate_v<Component>);
  static_assert(reflection::Reflected<Component>);

  constexpr auto properties{
      reflection::ReflectionTraits<Component>::GetProperties()};
  static_assert(std::is_same_v<std::remove_cv_t<decltype(properties)>,
                               std::tuple<Properties...>>);

  const auto check{[](const auto& actual, const auto& expected_property) {
    CHECK(std::string_view{actual.name} ==
          std::string_view{expected_property.name});
    CHECK(actual.member == expected_property.member);
  }};

  [&]<usize... I>(std::index_sequence<I...>) {
    (check(std::get<I>(properties), expected), ...);
  }(std::index_sequence_for<Properties...>{});
}
}  // namespace

TEST_CASE("Generated transform components preserve their contracts",
          "[comet][component]") {
  using Root = transform::TransformRootComponent;
  using T = transform::TransformComponent;
  using reflection::MakeProperty;

  CheckComponentProperties<Root>(
      MakeProperty<Root, bool>("is_child_dirty", &Root::is_child_dirty));
  CheckComponentProperties<T>(
      MakeProperty<T, bool>("is_dirty", &T::is_dirty),
      MakeProperty<T, entity::EntityId>("root_entity_id", &T::root_entity_id),
      MakeProperty<T, entity::EntityId>("parent_entity_id",
                                       &T::parent_entity_id),
      MakeProperty<T, math::Mat4>("local", &T::local),
      MakeProperty<T, math::Mat4>("global", &T::global));

  const Root root{};
  const T transform{};
  CHECK_FALSE(root.is_child_dirty);
  CHECK_FALSE(transform.is_dirty);
  CHECK(transform.root_entity_id == entity::kInvalidEntityId);
  CHECK(transform.parent_entity_id == entity::kInvalidEntityId);
  CHECK(transform.local == math::Mat4{1.0f});
  CHECK(transform.global == math::Mat4{1.0f});
}

TEST_CASE("Generated geometry components preserve their contracts",
          "[comet][component]") {
  using Static = geometry::StaticModelComponent;
  using Skeletal = geometry::SkeletalModelComponent;
  using Skeleton = geometry::SkeletonComponent;
  using Mesh = geometry::MeshComponent;
  using reflection::MakeProperty;

  CheckComponentProperties<Static>(
      MakeProperty<Static, entity::EntityId>("entity_id", &Static::entity_id),
      MakeProperty<Static, resource::StaticModelResourceHandle>(
          "resource_handle", &Static::resource_handle));
  CheckComponentProperties<Skeletal>(
      MakeProperty<Skeletal, entity::EntityId>("entity_id",
                                               &Skeletal::entity_id),
      MakeProperty<Skeletal, resource::SkeletalModelResourceHandle>(
          "resource_handle", &Skeletal::resource_handle));
  CheckComponentProperties<Skeleton>(
      MakeProperty<Skeleton, resource::SkeletonResourceHandle>(
          "resource_handle", &Skeleton::resource_handle));
  CheckComponentProperties<Mesh>(
      MakeProperty<Mesh, entity::EntityId>("entity_id", &Mesh::entity_id),
      MakeProperty<Mesh, entity::EntityId>("model_entity_id",
                                           &Mesh::model_entity_id),
      MakeProperty<Mesh, geometry::MeshHandle>("mesh_handle",
                                               &Mesh::mesh_handle),
      MakeProperty<Mesh, resource::MaterialResourceId>(
          "material_resource_id", &Mesh::material_resource_id));

  constexpr Static static_model{};
  constexpr Skeletal skeletal_model{};
  constexpr Skeleton skeleton{};
  constexpr Mesh mesh{};

  CHECK(static_model.entity_id == entity::kInvalidEntityId);
  CHECK(static_model.resource_handle.IsInvalid());
  CHECK(skeletal_model.entity_id == entity::kInvalidEntityId);
  CHECK(skeletal_model.resource_handle.IsInvalid());
  CHECK(skeleton.resource_handle.IsInvalid());
  CHECK(mesh.entity_id == entity::kInvalidEntityId);
  CHECK(mesh.model_entity_id == entity::kInvalidEntityId);
  CHECK(mesh.mesh_handle.IsInvalid());
  CHECK(mesh.material_resource_id.IsInvalid());
}

TEST_CASE("Generated model topology components preserve their contracts",
          "[comet][component]") {
  using Node = geometry::ModelNodeComponent;
  using Reference = geometry::ModelMeshReferenceComponent;
  using reflection::MakeProperty;
  CheckComponentProperties<Node>(
      MakeProperty<Node, entity::EntityId>("model_entity_id",
                                           &Node::model_entity_id),
      MakeProperty<Node, u32>("node_index", &Node::node_index));
  CheckComponentProperties<Reference>(
      MakeProperty<Reference, u32>("reference_index",
                                   &Reference::reference_index));
  constexpr Node node{};
  constexpr Reference reference{};
  CHECK(node.model_entity_id == entity::kInvalidEntityId);
  CHECK(node.node_index == 0);
  CHECK(reference.reference_index == 0);
}

TEST_CASE("Generated animation component preserves its contract",
          "[comet][component]") {
  using T = animation::AnimationComponent;
  using reflection::MakeProperty;

  CheckComponentProperties<T>(
      MakeProperty<T, resource::AnimationClipResourceHandle>(
          "clip_handle", &T::clip_handle),
      MakeProperty<T, f64>("start_time", &T::start_time),
      MakeProperty<T, animation::FrameIndex>("frame", &T::frame),
      MakeProperty<T, f32>("speed", &T::speed),
      MakeProperty<T, bool>("is_loop", &T::is_loop),
      MakeProperty<T, animation::AnimationOverrideFlags>("override_flags",
                                                          &T::override_flags));

  constexpr T component{};
  CHECK(component.clip_handle.IsInvalid());
  CHECK(component.start_time == 0.0);
  CHECK(component.frame == 0);
  CHECK(component.speed == 1.0f);
  CHECK_FALSE(component.is_loop);
  CHECK(component.override_flags == animation::kAnimationOverrideFlagBitsNone);
}
}  // namespace comettests
}  // namespace comet
