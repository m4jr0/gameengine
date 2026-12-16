// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/scene/scene_document.h"
////////////////////////////////////////////////////////////////////////////////

namespace comet {
namespace scene {
SceneDocument GenerateSceneDocument(memory::Allocator* allocator) {
  COMET_ASSERT(allocator != nullptr, "scene::GenerateSceneDocument",
               "allocator is null");

  return {.version = kSceneDocumentVersion,
          .name = TString::WithAllocator(allocator),
          .entities = Array<SceneEntity>{allocator},
          .transforms = Array<SceneTransformEntry>{allocator},
          .static_models = Array<SceneStaticModelEntry>{allocator},
          .meshes = Array<SceneMeshEntry>{allocator},
          .skeletons = Array<SceneSkeletonEntry>{allocator},
          .skinned_meshes = Array<SceneSkinnedMeshEntry>{allocator},
          .animations = Array<SceneAnimationEntry>{allocator},
          .lights = Array<SceneLightEntry>{allocator},
          .cameras = Array<SceneCameraEntry>{allocator}};
}
}  // namespace scene
}  // namespace comet
