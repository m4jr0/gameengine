// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/resource/scene/scene_resource_handler.h"
////////////////////////////////////////////////////////////////////////////////

namespace comet {
namespace resource {
ResourceFile SceneResourceHandler::Pack(const SceneResource& resource,
                                        CompressionMode compression_mode) {
  if (compression_mode != CompressionMode::None) return {};
  return PackSceneResource(resource, byte_allocator_);
}

void SceneResourceHandler::Unpack(const ResourceFile& file,
                                  ResourceLifeSpan life_span,
                                  SceneResource* resource) {
  if (TryUnpackSceneResource(file, byte_allocator_,
                             ResolveAllocator(byte_allocator_, life_span),
                             *resource)) {
    resource->life_span = life_span;
  }
}
}  // namespace resource
}  // namespace comet
