// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_RESOURCE_PRISM_PRISM_RESOURCE_HANDLER_H_
#define COMET_RUNTIME_RESOURCE_PRISM_PRISM_RESOURCE_HANDLER_H_

#include "comet/data/resource/prism/prism_resource.h"
#include "comet/runtime/resource/resource_handler.h"

namespace comet {
namespace resource {
template <PrismRecord T>
class PrismResourceHandler final
    : public ResourceHandler<PrismResourceTag<T>, PrismResource<T>> {
 public:
  using Base = ResourceHandler<PrismResourceTag<T>, PrismResource<T>>;
  explicit PrismResourceHandler(
      const ResourceHandlerDescr& descr, PrismReadLimits limits = {})
      : Base{descr}, limits_{limits} {}

  [[nodiscard]] ResourceFile Pack(
      const PrismResource<T>& resource, CompressionMode mode) override {
    return PackPrismResource(resource, mode, this->byte_allocator_);
  }

  void Unpack(
      const ResourceFile& file, ResourceLifeSpan life_span,
      PrismResource<T>* resource) override {
    auto* allocator{this->ResolveAllocator(this->byte_allocator_, life_span)};
    if (TryUnpackPrismResource(
            file, this->byte_allocator_, allocator, *resource, limits_)) {
      resource->life_span = life_span;
    }
  }

 private:
  PrismReadLimits limits_{};
};
}  // namespace resource
}  // namespace comet

#endif  // COMET_RUNTIME_RESOURCE_PRISM_PRISM_RESOURCE_HANDLER_H_
