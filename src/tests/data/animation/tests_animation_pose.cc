// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <bit>
#include <cmath>
#include <limits>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/math_compression.h"
#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/data/animation/utils/animation_clip_utils.h"
#include "comet/data/resource/animation/animation_resource.h"
#include "comet/data/resource/model/model_resource.h"
#include "comet/data/resource/prism/prism_resource.h"

TEST_CASE(
    "Half floats preserve the cooked pose encoding", "[comet][animation]") {
  using namespace comet;
  STATIC_REQUIRE(Binary16::kSignMask == 0x8000u);
  STATIC_REQUIRE(Binary32::kFractionMask == 0x7fffffu);
  STATIC_REQUIRE(Binary64::kInfinity == 0x7ff0000000000000ULL);
  STATIC_REQUIRE(Binary64::kBias == 1023);
  STATIC_REQUIRE(math::RoundShiftRight(kU32Max, 1) == 0x80000000u);
  STATIC_REQUIRE(math::RoundShiftRight(kU64Max, 0) == kU64Max);
  STATIC_REQUIRE(math::RoundShiftRight(kU64Max, 64) == 1);
  STATIC_REQUIRE(math::RoundShiftRight(kU64Max, 65) == 0);
  // All payload bits fall outside the retained fraction.
  CHECK(math::PackHalf(std::bit_cast<f32>(u32{0x7f800001})) == 0x7c01);
  STATIC_REQUIRE(math::PackHalf(1.0f) == 0x3c00);
  STATIC_REQUIRE(math::PackHalf(-.0f) == 0x8000);
  STATIC_REQUIRE(math::PackHalf(1.0f + 0x1p-11f) == 0x3c01);
  STATIC_REQUIRE(math::PackHalf(0x1p-25f) == 1);
  STATIC_REQUIRE(math::PackHalf(65520.0f) == 0x7c00);
  STATIC_REQUIRE(math::UnpackHalf(1) == 0x1p-24f);
  STATIC_REQUIRE(math::UnpackHalf(0x7bff) == 65504.0f);

  for (u32 bits{0}; bits <= kU16Max; ++bits) {
    const auto half{static_cast<u16>(bits)};
    if (math::PackHalf(math::UnpackHalf(half)) != half) {
      FAIL("Half-float round trip failed for " << bits);
    }
  }
}

TEST_CASE("Half-float midpoints round away from zero", "[comet][animation]") {
  using namespace comet;
  STATIC_REQUIRE(math::PackHalf(0x1p-26f) == 0);
  STATIC_REQUIRE(math::PackHalf(-0x1p-26f) == 0x8000);
  STATIC_REQUIRE(math::PackHalf(-65520.0f) == 0xfc00);

  // Every midpoint between adjacent finite halves is exact in binary32.
  constexpr u16 kMaxFinite{0x7bff};
  constexpr u16 kSign{0x8000};
  for (u16 lower{0}; lower < kMaxFinite; ++lower) {
    const auto upper{static_cast<u16>(lower + 1)};
    const auto midpoint{
        (math::UnpackHalf(lower) + math::UnpackHalf(upper)) * .5f};
    if (math::PackHalf(midpoint) != upper ||
        math::PackHalf(-midpoint) != (upper | kSign)) {
      FAIL("Incorrect midpoint rounding above half " << lower);
    }
  }
}

TEST_CASE(
    "Compressed joint poses preserve quaternion hemisphere and scale",
    "[comet][animation]") {
  using namespace comet;
  const math::Quat rotation{-.5f, .5f, .5f, .5f};
  for (const auto scale : {.01f, 1.0f, 2.0f, 100.0f}) {
    const auto pose{animation::JointPose{rotation, {1.0f, -2.0f, 3.0f}, scale}};
    const auto a{
        animation::DecompressJointPose(animation::CompressJointPose(pose))};
    const auto b{animation::DecompressJointPose(
        animation::CompressJointPose(
            animation::JointPose{-rotation, pose.translation, scale}))};
    CHECK(std::abs(a.scale - scale) < scale * .001f);
    CHECK(a.rotation == b.rotation);
    // This rotation maps +X to +Z, not +Y (the opposite rotation).
    const auto direction{a.rotation * math::Vec3{1.0f, .0f, .0f}};
    CHECK(std::abs(direction.x) < .0001f);
    CHECK(std::abs(direction.y) < .0001f);
    CHECK(std::abs(direction.z - 1.0f) < .0001f);
  }
}

TEST_CASE(
    "Prism skeletons and animation clips validate identity before publication",
    "[comet][animation][resource]") {
  using namespace comet;
  using namespace resource;
  memory::SystemAllocator allocator{};
  SkeletonResource skeleton{};
  skeleton.id = 42;
  skeleton.type_id = SkeletonResource::kResourceTypeId;
  skeleton.skeleton.id = skeleton.id;
  skeleton.skeleton.joints = Array<geometry::SkeletonJoint>{&allocator};
  skeleton.skeleton.joints.EmplaceLast();
  AnimationClipResource animation{};
  animation.id = 43;
  animation.type_id = AnimationClipResource::kResourceTypeId;
  animation.clip.id = comet::animation::AnimationClipId{animation.id};
  animation.clip.frames_per_second = 30;
  animation.clip.frame_count = 1;
  animation.clip.samples =
      Array<comet::animation::CompressedAnimationSample>{&allocator};
  auto& sample{animation.clip.samples.EmplaceLast()};
  sample.joint_poses = Array<comet::animation::CompressedJointPose>{&allocator};
  sample.joint_poses.EmplaceLast();

  for (const auto compression : {CompressionMode::None, CompressionMode::Lz4}) {
    SkeletonResource decoded_skeleton{};
    AnimationClipResource decoded_animation{};
    auto packed_skeleton{
        PackSkeletonResource(skeleton, compression, &allocator)};
    auto packed_animation{
        PackAnimationClipResource(animation, compression, &allocator)};
    REQUIRE(TryUnpackSkeletonResource(
        packed_skeleton, &allocator, &allocator, &decoded_skeleton));
    REQUIRE(TryUnpackAnimationClipResource(
        packed_animation, &allocator, &allocator, &decoded_animation));
    CHECK(decoded_skeleton.id == skeleton.id);
    CHECK(decoded_animation.id == animation.id);

    // A truncated block can still have consistent outer file lengths.
    for (auto* file : {&packed_skeleton, &packed_animation}) {
      file->data.Resize(--file->packed_data_size);
      if (compression == CompressionMode::None) --file->data_size;
    }

    CHECK_FALSE(TryUnpackSkeletonResource(
        packed_skeleton, &allocator, &allocator, &decoded_skeleton));
    CHECK_FALSE(TryUnpackAnimationClipResource(
        packed_animation, &allocator, &allocator, &decoded_animation));
    CHECK(decoded_skeleton.skeleton.joints.GetSize() == 1);
    REQUIRE(decoded_animation.clip.samples.GetSize() == 1);
    CHECK(decoded_animation.clip.samples[0].joint_poses.GetSize() == 1);

    packed_skeleton = PackSkeletonResource(skeleton, compression, &allocator);
    packed_animation =
        PackAnimationClipResource(animation, compression, &allocator);
    CHECK(packed_skeleton.data_size == GetSkeletonSize(skeleton));
    CHECK(packed_animation.data_size == GetAnimationClipSize(animation));

    packed_skeleton.resource_id = animation.id;
    packed_animation.resource_id = skeleton.id;
    CHECK_FALSE(TryUnpackSkeletonResource(
        packed_skeleton, &allocator, &allocator, &decoded_skeleton));
    CHECK_FALSE(TryUnpackAnimationClipResource(
        packed_animation, &allocator, &allocator, &decoded_animation));
    CHECK(decoded_skeleton.id == skeleton.id);
    CHECK(decoded_animation.id == animation.id);
  }

  animation.clip.frames_per_second = 0;
  CHECK_FALSE(ValidatePrism(animation.clip));
  CHECK(PackAnimationClipResource(animation, CompressionMode::None, &allocator)
            .data.IsEmpty());

  animation.clip.frames_per_second = 30;
  animation.clip.frame_count = 0;
  CHECK_FALSE(ValidatePrism(animation.clip));

  animation.clip.frame_count = 2;
  // Only the resource validator can compare the declared count to the samples.
  CHECK(ValidatePrism(animation.clip));
  CHECK(PackAnimationClipResource(animation, CompressionMode::None, &allocator)
            .data.IsEmpty());
  animation.clip.frame_count = 1;

  const auto valid{
      PackSkeletonResource(skeleton, CompressionMode::None, &allocator)};
  SkeletonResource loaded{};
  REQUIRE(TryUnpackSkeletonResource(valid, &allocator, &allocator, &loaded));

  const auto* previous{loaded.skeleton.joints.GetData()};
  skeleton.skeleton.joints[0].bind_pose_inv[1][2] =
      std::numeric_limits<f32>::infinity();
  CHECK(PackSkeletonResource(skeleton, CompressionMode::None, &allocator)
            .data.IsEmpty());
  const auto invalid{
      resource::PackPrismValue(skeleton, skeleton.skeleton, &allocator)};
  REQUIRE_FALSE(invalid.data.IsEmpty());
  CHECK_FALSE(
      TryUnpackSkeletonResource(invalid, &allocator, &allocator, &loaded));
  CHECK(loaded.skeleton.joints.GetData() == previous);

  skeleton.skeleton.joints[0].bind_pose_inv = math::Mat4{1.0f};
  skeleton.skeleton.id = animation.id;
  CHECK(PackSkeletonResource(skeleton, CompressionMode::None, &allocator)
            .data.IsEmpty());
}
