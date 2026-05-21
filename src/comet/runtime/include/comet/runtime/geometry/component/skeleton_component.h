// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_GEOMETRY_COMPONENT_SKELETON_COMPONENT_H_
#define COMET_RUNTIME_GEOMETRY_COMPONENT_SKELETON_COMPONENT_H_

#include "comet/core/essentials.h"
#include "comet/data/resource/model/model_resource.h"
#include "comet/runtime/resource/model/model_resource_handle.h"

namespace comet {
namespace geometry {
struct SkeletonComponent {
  resource::SkeletonResourceHandle resource_handle{};
};
}  // namespace geometry
}  // namespace comet

#endif  // COMET_RUNTIME_GEOMETRY_COMPONENT_SKELETON_COMPONENT_H_
