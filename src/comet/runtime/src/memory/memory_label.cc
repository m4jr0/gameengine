// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/memory/memory_label.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/runtime/memory/memory_tag.h"
#include "comet/core/debug/debug_label.h"

namespace comet {
namespace memory {
#ifdef COMET_ALLOW_CUSTOM_MEMORY_TAG_LABELS
namespace {
GetCustomMemoryTagLabelFunc get_custom_memory_tag_label_func{nullptr};
}  // namespace

void AttachGetCustomMemoryTagLabelFunc(GetCustomMemoryTagLabelFunc func) {
  COMET_ASSERT(func != nullptr,
               "memory_label::AttachGetCustomMemoryTagLabelFunc",
               "custom memory tag label function is null");
  get_custom_memory_tag_label_func = func;
}

void DetachGetCustomMemoryTagLabelFunc() {
  get_custom_memory_tag_label_func = nullptr;
}
#endif  // COMET_ALLOW_CUSTOM_MEMORY_TAG_LABELS

const schar* GetMemoryTagLabel(MemoryTag tag) {
  switch (tag) {
    case memory::kEngineMemoryTagUntagged:
      return "untagged";
    case memory::kEngineMemoryTagConfig:
      return "config";
    case memory::kEngineMemoryTagCore:
      return "core";
    case memory::kEngineMemoryTagStringId:
      return "string_id";
    case memory::kEngineMemoryTagTaggedHeap:
      return "tagged_heap";
    case memory::kEngineMemoryTagGid:
      return "gid";
    case memory::kEngineMemoryTagFrame:
      return "frame";
    case memory::kEngineMemoryTagFrameExtended:
      return "frame_extended";
    case memory::kEngineMemoryTagDoubleFrame:
      return "double_frame";
    case memory::kEngineMemoryTagDoubleFrameExtended1:
      return "double_frame_extended_1";
    case memory::kEngineMemoryTagDoubleFrameExtended2:
      return "double_frame_extended_2";
    case memory::kEngineMemoryTagContinuation:
      return "continuation";
    case memory::kEngineMemoryTagGeometry:
      return "geometry";
    case memory::kEngineMemoryTagRender:
      return "render";
    case memory::kEngineMemoryTagRenderInternal:
      return "render_internal";
    case memory::kEngineMemoryTagRenderDevice:
      return "render_device (VRAM)";
    case memory::kEngineMemoryTagResource:
      return "resource";
    case memory::kEngineMemoryTagResourceGlobal:
      return "resource_global";
    case memory::kEngineMemoryTagResourceGlobalExtended:
      return "resource_global_extended";
    case memory::kEngineMemoryTagResourceScene:
      return "resource_scene";
    case memory::kEngineMemoryTagResourceSceneExtended:
      return "resource_scene_extended";
    case memory::kEngineMemoryTagResourceAnimationHandler:
      return "resource_animation_handler";
    case memory::kEngineMemoryTagResourceMaterialHandler:
      return "resource_material_handler";
    case memory::kEngineMemoryTagResourceStaticModelHandler:
      return "resource_static_model_handler";
    case memory::kEngineMemoryTagResourceSkeletalModelHandler:
      return "resource_skeletal_model_handler";
    case memory::kEngineMemoryTagResourceSkeletonHandler:
      return "resource_skeleton_handler";
    case memory::kEngineMemoryTagResourceAnimationClipHandler:
      return "resource_animation_clip_handler";
    case memory::kEngineMemoryTagResourceShaderModuleHandler:
      return "resource_shader_module_handler";
    case memory::kEngineMemoryTagResourceShaderHandler:
      return "resource_shader_handler";
    case memory::kEngineMemoryTagResourceSceneHandler:
      return "resource_scene_handler";
    case memory::kEngineMemoryTagResourceTextureHandler:
      return "resource_texture_handler";
    case memory::kEngineMemoryTagResourceAnimation:
      return "resource_animation";
    case memory::kEngineMemoryTagResourceTexture:
      return "resource_texture";
    case memory::kEngineMemoryTagEntity:
      return "entity";
    case memory::kEngineMemoryTagPendingEntity1:
      return "pending_entity_1";
    case memory::kEngineMemoryTagPendingEntity1Extended:
      return "pending_entity_1_extended";
    case memory::kEngineMemoryTagPendingEntity2:
      return "pending_entity_2";
    case memory::kEngineMemoryTagPendingEntity2Extended:
      return "pending_entity_2_extended";
    case memory::kEngineMemoryTagFiber:
      return "fiber";
    case memory::kEngineMemoryTagEvent:
      return "event";
    case memory::kEngineMemoryTagDebug:
      return "debug";
    case memory::kEngineMemoryTagMainThread:
      return "main_thread";
    case memory::kEngineMemoryTagScenePreparation:
      return "scene_preparation";
    case memory::kEngineMemoryTagScenePreparationExtended:
      return "scene_preparation_extended";
    case memory::kEngineMemoryTagSceneInstance:
      return "scene_instance";
    case memory::kEngineMemoryTagSceneInstanceExtended:
      return "scene_instance_extended";
    case memory::kEngineMemoryTagModelScratch:
      return "model_scratch";
    case memory::kEngineMemoryTagStaticModelJobs:
      return "static_model_jobs";
    case memory::kEngineMemoryTagSkeletalModelJobs:
      return "skeletal_model_jobs";
    case memory::kEngineMemoryTagUserBase:
      return "user_base (should not be used)";
    case memory::kEngineMemoryTagInvalid:
      return "invalid (please investigate)";
#ifdef COMET_ALLOW_CUSTOM_MEMORY_TAG_LABELS
    default:
      if (get_custom_memory_tag_label_func != nullptr) {
        const auto* result{get_custom_memory_tag_label_func(tag)};

        if (result != nullptr) {
          return result;
        }
      }
#endif  // COMET_ALLOW_CUSTOM_MEMORY_TAG_LABELS
  }

  return kUnknownLabel;
}
}  // namespace memory
}  // namespace comet
