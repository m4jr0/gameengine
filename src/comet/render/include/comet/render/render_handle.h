// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_RENDER_HANDLE_H_
#define COMET_RENDER_RENDER_HANDLE_H_

#include "comet/core/essentials.h"
#include "comet/core/handle/handle.h"

namespace comet {
namespace render {
struct TextureTag {};
using TextureHandle = Handle<TextureTag>;

struct ShaderTag {};
using ShaderHandle = Handle<ShaderTag>;

struct ShaderModuleTag {};
using ShaderModuleHandle = Handle<ShaderModuleTag>;

struct MaterialTag {};
using MaterialHandle = Handle<MaterialTag>;

struct RenderPassHandleTag {};
using RenderPassHandle = Handle<RenderPassHandleTag>;

struct PipelineHandleTag {};
using PipelineHandle = Handle<PipelineHandleTag>;

struct PipelineLayoutHandleTag {};
using PipelineLayoutHandle = Handle<PipelineLayoutHandleTag>;

struct SamplerTag {};
using SamplerHandle = Handle<SamplerTag>;
}  // namespace render
}  // namespace comet

#endif  // COMET_RENDER_RENDER_HANDLE_H_
