// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SCENE_SCENE_MEMORY_CONTEXT_H_
#define COMET_RUNTIME_SCENE_SCENE_MEMORY_CONTEXT_H_

#include "comet/runtime/memory/allocator/stack_allocator.h"

namespace comet {
namespace scene {
// SceneManager owns one arena. Only the authored ID lookup and entity list
// live here. Their lifetime ends together at the unload fence.
class SceneMemoryContext {
 public:
  void Initialize() {
    storage_.Configure(memory::StackAllocatorConfig{kInitialCapacity_});
    storage_.Initialize();
  }

  void Clear() { storage_.Clear(); }
  void Destroy() { storage_.Destroy(); }

  memory::Allocator& GetAllocator() noexcept { return storage_; }

 private:
  static constexpr usize kInitialCapacity_{256 * 1024};
  memory::FiberStackAllocator storage_{
      kInitialCapacity_, memory::kEngineMemoryTagSceneInstance,
      memory::kEngineMemoryTagSceneInstanceExtended};
};
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SCENE_SCENE_MEMORY_CONTEXT_H_
