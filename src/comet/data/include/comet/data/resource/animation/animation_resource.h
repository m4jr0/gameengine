// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_ANIMATION_ANIMATION_RESOURCE_H_
#define COMET_DATA_RESOURCE_ANIMATION_ANIMATION_RESOURCE_H_

#include "comet/core/essentials.h"
#include "comet/data/animation/animation_clip.h"
#include "comet/data/resource/common.h"
#include "comet/data/resource/resource.h"
#include "comet/data/resource/resource_file.h"

namespace comet {
namespace resource {
struct AnimationClipResourceTag {};

using AnimationClipResourceId = ResourceIdT<AnimationClipResourceTag>;

struct AnimationClipResourceDescr {
  static constexpr u8 kVersion{1};
  u8 version{kVersion};
};

struct AnimationClipResource : Resource {
  using Id = AnimationClipResourceId;
  using TypeId = ResourceTypeId;
  using TypeName = ResourceTypeName;

  static constexpr TypeName kResourceTypeName{"animation_clip"};
  static const TypeId kResourceTypeId;

  AnimationClipResourceDescr descr{};
  animation::CompressedAnimationClip clip{};

  Id GetId() const noexcept;
};

usize GetAnimationClipSize(const AnimationClipResource& resource);
ResourceFile PackAnimationClipResource(const AnimationClipResource& resource,
                                       CompressionMode compression_mode,
                                       memory::Allocator* allocator);

void UnpackAnimationClipResource(const ResourceFile& file,
                                 memory::Allocator* scratch_allocator,
                                 memory::Allocator* payload_allocator,
                                 AnimationClipResource* resource);
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_ANIMATION_ANIMATION_RESOURCE_H_
