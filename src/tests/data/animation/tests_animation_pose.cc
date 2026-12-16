// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include <cmath>

#include "catch2/catch_test_macros.hpp"

#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/data/animation/utils/animation_clip_utils.h"
#include "comet/data/resource/animation/animation_resource.h"
#include "comet/data/resource/model/model_resource.h"

TEST_CASE("Compressed joint poses preserve quaternion hemisphere and scale",
          "[comet][animation]") {
  using namespace comet;
  const math::Quat rotation{-.5f, .5f, .5f, .5f};
  for (const auto scale : {.01f, 1.0f, 2.0f, 100.0f}) {
    const auto pose{animation::JointPose{rotation, {1.0f, -2.0f, 3.0f}, scale}};
    const auto a{animation::DecompressJointPose(animation::CompressJointPose(pose))};
    const auto b{animation::DecompressJointPose(animation::CompressJointPose(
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


TEST_CASE("Legacy cooked skeleton and animation encodings require recooking",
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
  animation.clip.samples = Array<comet::animation::CompressedAnimationSample>{&allocator};
  auto& sample{animation.clip.samples.EmplaceLast()};
  sample.joint_poses = Array<comet::animation::CompressedJointPose>{&allocator};
  sample.joint_poses.EmplaceLast();

  for (const auto compression : {CompressionMode::None, CompressionMode::Lz4}) {
    skeleton.descr.version = SkeletonResourceDescr::kVersion;
    animation.descr.version = AnimationClipResourceDescr::kVersion;
    SkeletonResource decoded_skeleton{};
    AnimationClipResource decoded_animation{};
    auto packed_skeleton{PackSkeletonResource(skeleton, compression, &allocator)};
    auto packed_animation{PackAnimationClipResource(animation, compression, &allocator)};
    UnpackSkeletonResource(packed_skeleton, &allocator, &allocator, &decoded_skeleton);
    UnpackAnimationClipResource(packed_animation, &allocator, &allocator, &decoded_animation);
    CHECK(decoded_skeleton.id == skeleton.id);
    CHECK(decoded_animation.id == animation.id);

    // Prior resources used a zero-filled descriptor of the same size.
    skeleton.descr.version = 0;
    animation.descr.version = 0;
    packed_skeleton = PackSkeletonResource(skeleton, compression, &allocator);
    packed_animation = PackAnimationClipResource(animation, compression, &allocator);
    SkeletonResource legacy_skeleton{};
    AnimationClipResource legacy_animation{};
    UnpackSkeletonResource(packed_skeleton, &allocator, &allocator, &legacy_skeleton);
    UnpackAnimationClipResource(packed_animation, &allocator, &allocator, &legacy_animation);
    CHECK_FALSE(legacy_skeleton.GetId());
    CHECK_FALSE(legacy_animation.GetId());
  }
}
