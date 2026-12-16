// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_RESOURCE_SCENE_SCENE_RESOURCE_HANDLER_H_
#define COMET_RUNTIME_RESOURCE_SCENE_SCENE_RESOURCE_HANDLER_H_

#include "comet/data/resource/scene/scene_resource.h"
#include "comet/runtime/resource/resource_handler.h"

namespace comet {
namespace resource {
class SceneResourceHandler : public ResourceHandler<SceneResourceTag, SceneResource> {
 public:
  explicit SceneResourceHandler(const ResourceHandlerDescr& descr)
      : ResourceHandler{descr} {}

  ResourceFile Pack(const SceneResource& resource,
                    CompressionMode compression_mode) override;
  void Unpack(const ResourceFile& file, ResourceLifeSpan life_span,
              SceneResource* resource) override;
};
}  // namespace resource
}  // namespace comet

#endif  // COMET_RUNTIME_RESOURCE_SCENE_SCENE_RESOURCE_HANDLER_H_
