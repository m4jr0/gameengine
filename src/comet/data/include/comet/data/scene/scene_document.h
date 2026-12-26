// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_SCENE_SCENE_DOCUMENT_H_
#define COMET_DATA_SCENE_SCENE_DOCUMENT_H_

#include "comet/core/essentials.h"
#include "comet/data/scene/scene_document.generated.h"

namespace comet {
namespace scene {
inline constexpr u32 kSceneDocumentVersion{1};
inline constexpr u32 kMaxSceneEntityCount{1000000};

// Initialize the document's owning containers with a caller-owned allocator.
SceneDocument GenerateSceneDocument(memory::Allocator* allocator);
}  // namespace scene
}  // namespace comet

#endif  // COMET_DATA_SCENE_SCENE_DOCUMENT_H_
