// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_RESOURCE_ANIMATION_ANIMATION_RESOURCE_HANDLE_H_
#define COMET_RUNTIME_RESOURCE_ANIMATION_ANIMATION_RESOURCE_HANDLE_H_

#include "comet/core/essentials.h"
#include "comet/data/animation/animation_id.h"
#include "comet/runtime/resource/runtime/loaded_resource_handle.h"

namespace comet {
namespace resource {
using AnimationClipResourceHandle =
    LoadedResourceHandle<animation::AnimationClipTag>;
}  // namespace resource
}  // namespace comet

#endif  // COMET_RUNTIME_RESOURCE_ANIMATION_ANIMATION_RESOURCE_HANDLE_H_
