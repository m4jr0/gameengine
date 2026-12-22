// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/animation/animation_resource.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/data/resource/resource_archive.h"

namespace comet {
namespace resource {
const AnimationClipResource::TypeId AnimationClipResource::kResourceTypeId{
    COMET_STRING_ID(AnimationClipResource::kResourceTypeName.data())};

AnimationClipResource::Id AnimationClipResource::GetId() const noexcept {
  return Id{id};
}

namespace {
bool ValidateClip(const AnimationClipResource& resource) {
  const auto& clip{resource.clip};
  if (!clip.id ||
      clip.id.GetValue() != resource.id ||
      !clip.frames_per_second ||
      !clip.frame_count ||
      clip.samples.GetSize() != clip.frame_count)
    return false;
  const auto joints{clip.samples[0].joint_poses.GetSize()};
  for (const auto& sample : clip.samples)
    if (sample.joint_poses.GetSize() != joints) return false;
  return true;
}
}  // namespace

usize GetAnimationClipSize(const AnimationClipResource& resource) {
  return internal::RecordSize(resource, resource.clip);
}

ResourceFile PackAnimationClipResource(const AnimationClipResource& resource,
                                       CompressionMode mode,
                                       memory::Allocator* allocator) {
  if (!ValidateClip(resource)) return {};
  return internal::PackRecord(resource, resource.clip, mode, allocator);
}

bool TryUnpackAnimationClipResource(const ResourceFile& file,
                                    memory::Allocator* scratch,
                                    memory::Allocator* allocator,
                                    AnimationClipResource* out) {
  return internal::TryUnpackRecord(file, scratch, allocator, out,
                                   &AnimationClipResource::clip, ValidateClip);
}
}  // namespace resource
}  // namespace comet
