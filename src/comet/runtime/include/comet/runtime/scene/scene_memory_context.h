// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_SCENE_SCENE_MEMORY_CONTEXT_H_
#define COMET_RUNTIME_SCENE_SCENE_MEMORY_CONTEXT_H_

#include "comet/runtime/memory/allocator/stack_allocator.h"

namespace comet {
namespace scene {
// The authored lookup lives until the unload fence. Staged loads have a
// separate lazy arena so cancellation cannot invalidate the active lookup.
class SceneMemoryContext {
 public:
  void Initialize() {
    storage_.Configure(memory::StackAllocatorConfig{kInitialCapacity_});
    storage_.Initialize();
  }

  void Clear() { storage_.Clear(); }
  void Destroy() {
    if (preparation_.IsInitialized()) preparation_.Destroy();
    storage_.Destroy();
  }

  memory::Allocator& GetPreparationAllocator() {
    if (!preparation_.IsInitialized()) {
      preparation_.Configure(memory::StackAllocatorConfig{kInitialCapacity_});
      preparation_.Initialize();
    }
    return preparation_;
  }

  void ClearPreparation() { preparation_.Clear(); }

  memory::Allocator& GetAllocator() noexcept { return storage_; }

 private:
  static constexpr usize kInitialCapacity_{256 * 1024};
  memory::FiberStackAllocator storage_{
      kInitialCapacity_, memory::kEngineMemoryTagSceneInstance,
      memory::kEngineMemoryTagSceneInstanceExtended};
  memory::FiberStackAllocator preparation_{
      kInitialCapacity_, memory::kEngineMemoryTagScenePreparation,
      memory::kEngineMemoryTagScenePreparationExtended};
};
}  // namespace scene
}  // namespace comet

#endif  // COMET_RUNTIME_SCENE_SCENE_MEMORY_CONTEXT_H_
