// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/resource/model/model_resource_handler.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/array.h"
#include "comet/core/memory/memory_utils.h"
#include "comet/data/geometry/mesh.h"
#include "comet/data/geometry/skeleton.h"

namespace comet {
namespace resource {
StaticModelResourceHandler::StaticModelResourceHandler(
    const ResourceHandlerDescr& descr)
    : Base{descr} {}

ResourceFile StaticModelResourceHandler::Pack(
    const StaticModelResource& resource, CompressionMode compression_mode) {
  return PackStaticModelResource(resource, compression_mode, byte_allocator_);
}

void StaticModelResourceHandler::Unpack(const ResourceFile& file,
                                        ResourceLifeSpan life_span,
                                        StaticModelResource* resource) {
  if (!UnpackStaticModelResource(file, byte_allocator_,
                                 ResolveAllocator(byte_allocator_, life_span),
                                 resource)) return;
  resource->life_span = life_span;
}

SkeletalModelResourceHandler::SkeletalModelResourceHandler(
    const ResourceHandlerDescr& descr)
    : Base{descr} {}

ResourceFile SkeletalModelResourceHandler::Pack(
    const SkeletalModelResource& resource, CompressionMode compression_mode) {
  return PackSkeletalModelResource(resource, compression_mode, byte_allocator_);
}

void SkeletalModelResourceHandler::Unpack(const ResourceFile& file,
                                          ResourceLifeSpan life_span,
                                          SkeletalModelResource* resource) {
  if (!UnpackSkeletalModelResource(file, byte_allocator_,
                                   ResolveAllocator(byte_allocator_, life_span),
                                   resource)) return;
  resource->life_span = life_span;
}

SkeletonResourceHandler::SkeletonResourceHandler(
    const ResourceHandlerDescr& descr)
    : Base{descr} {}

ResourceFile SkeletonResourceHandler::Pack(const SkeletonResource& resource,
                                           CompressionMode compression_mode) {
  return PackSkeletonResource(resource, compression_mode, byte_allocator_);
}

void SkeletonResourceHandler::Unpack(const ResourceFile& file,
                                     ResourceLifeSpan life_span,
                                     SkeletonResource* resource) {
  UnpackSkeletonResource(file, byte_allocator_,
                         ResolveAllocator(byte_allocator_, life_span),
                         resource);
  resource->life_span = life_span;
}
}  // namespace resource
}  // namespace comet
