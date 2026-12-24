// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/render/utils/shader_utils.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/logger/logging.h"
#include "comet/core/string/c_string.h"

namespace comet {
namespace render {
Alignment GetScalarAlignment(ShaderVariableType type) {
  switch (type) {
    case ShaderVariableType::B32:
    case ShaderVariableType::S32:
    case ShaderVariableType::U32:
    case ShaderVariableType::F32:
      return 4;

    case ShaderVariableType::F64:
      return 8;

    case ShaderVariableType::B32Vec2:
    case ShaderVariableType::B32Vec3:
    case ShaderVariableType::B32Vec4:
    case ShaderVariableType::S32Vec2:
    case ShaderVariableType::S32Vec3:
    case ShaderVariableType::S32Vec4:
    case ShaderVariableType::U32Vec2:
    case ShaderVariableType::U32Vec3:
    case ShaderVariableType::U32Vec4:
    case ShaderVariableType::Vec2:
    case ShaderVariableType::Vec3:
    case ShaderVariableType::Vec4:
      return 4;

    case ShaderVariableType::F64Vec2:
    case ShaderVariableType::F64Vec3:
    case ShaderVariableType::F64Vec4:
      return 8;

    case ShaderVariableType::Mat2x2:
    case ShaderVariableType::Mat2x3:
    case ShaderVariableType::Mat2x4:
    case ShaderVariableType::Mat3x2:
    case ShaderVariableType::Mat3x3:
    case ShaderVariableType::Mat3x4:
    case ShaderVariableType::Mat4x2:
    case ShaderVariableType::Mat4x3:
    case ShaderVariableType::Mat4x4:
      return 4;

    default:
      return kInvalidAlignment;
  }
}

Alignment GetStd140Alignment(ShaderVariableType type) {
  switch (type) {
    case ShaderVariableType::B32:
    case ShaderVariableType::S32:
    case ShaderVariableType::U32:
    case ShaderVariableType::F32:
      return 4;

    case ShaderVariableType::F64:
      return 8;

    case ShaderVariableType::B32Vec2:
    case ShaderVariableType::S32Vec2:
    case ShaderVariableType::U32Vec2:
    case ShaderVariableType::Vec2:
      return 8;

    case ShaderVariableType::B32Vec3:
    case ShaderVariableType::B32Vec4:
    case ShaderVariableType::S32Vec3:
    case ShaderVariableType::S32Vec4:
    case ShaderVariableType::U32Vec3:
    case ShaderVariableType::U32Vec4:
    case ShaderVariableType::Vec3:
    case ShaderVariableType::Vec4:
      return 16;

    case ShaderVariableType::F64Vec2:
      return 16;

    case ShaderVariableType::F64Vec3:
    case ShaderVariableType::F64Vec4:
      return 32;

    case ShaderVariableType::Mat2x2:
    case ShaderVariableType::Mat2x3:
    case ShaderVariableType::Mat2x4:
    case ShaderVariableType::Mat3x2:
    case ShaderVariableType::Mat3x3:
    case ShaderVariableType::Mat3x4:
    case ShaderVariableType::Mat4x2:
    case ShaderVariableType::Mat4x3:
    case ShaderVariableType::Mat4x4:
      return 16;

    default:
      return kInvalidAlignment;
  }
}

Alignment GetStd430Alignment(ShaderVariableType type) {
  switch (type) {
    case ShaderVariableType::B32:
    case ShaderVariableType::S32:
    case ShaderVariableType::U32:
    case ShaderVariableType::F32:
      return 4;

    case ShaderVariableType::F64:
      return 8;

    case ShaderVariableType::B32Vec2:
    case ShaderVariableType::S32Vec2:
    case ShaderVariableType::U32Vec2:
    case ShaderVariableType::Vec2:
      return 8;

    case ShaderVariableType::B32Vec3:
    case ShaderVariableType::B32Vec4:
    case ShaderVariableType::S32Vec3:
    case ShaderVariableType::S32Vec4:
    case ShaderVariableType::U32Vec3:
    case ShaderVariableType::U32Vec4:
    case ShaderVariableType::Vec3:
    case ShaderVariableType::Vec4:
      return 16;

    case ShaderVariableType::F64Vec2:
      return 16;

    case ShaderVariableType::F64Vec3:
    case ShaderVariableType::F64Vec4:
      return 32;

    case ShaderVariableType::Mat2x2:
    case ShaderVariableType::Mat2x3:
    case ShaderVariableType::Mat2x4:
      return 8;

    case ShaderVariableType::Mat3x2:
    case ShaderVariableType::Mat3x3:
    case ShaderVariableType::Mat3x4:
    case ShaderVariableType::Mat4x2:
    case ShaderVariableType::Mat4x3:
    case ShaderVariableType::Mat4x4:
      return 16;

    default:
      return kInvalidAlignment;
  }
}

ShaderVariableSize GetShaderVariableTypeSize(ShaderVariableType type) {
  switch (type) {
    case ShaderVariableType::B32:
    case ShaderVariableType::S32:
    case ShaderVariableType::U32:
    case ShaderVariableType::F32:
      return 4;

    case ShaderVariableType::B32Vec2:
    case ShaderVariableType::S32Vec2:
    case ShaderVariableType::U32Vec2:
    case ShaderVariableType::Vec2:
      return 2 * 4;

    case ShaderVariableType::B32Vec3:
    case ShaderVariableType::S32Vec3:
    case ShaderVariableType::U32Vec3:
    case ShaderVariableType::Vec3:
      return 3 * 4;

    case ShaderVariableType::B32Vec4:
    case ShaderVariableType::S32Vec4:
    case ShaderVariableType::U32Vec4:
    case ShaderVariableType::Vec4:
      return 4 * 4;

    case ShaderVariableType::F64:
      return 8;

    case ShaderVariableType::F64Vec2:
      return 2 * 8;

    case ShaderVariableType::F64Vec3:
      return 3 * 8;

    case ShaderVariableType::F64Vec4:
      return 4 * 8;

    case ShaderVariableType::Mat2x2:
      return 2 * 2 * 4;

    case ShaderVariableType::Mat2x3:
    case ShaderVariableType::Mat3x2:
      return 2 * 3 * 4;

    case ShaderVariableType::Mat3x3:
      return 3 * 3 * 4;

    case ShaderVariableType::Mat2x4:
    case ShaderVariableType::Mat4x2:
      return 2 * 4 * 4;

    case ShaderVariableType::Mat3x4:
    case ShaderVariableType::Mat4x3:
      return 3 * 4 * 4;

    case ShaderVariableType::Mat4x4:
      return 4 * 4 * 4;

    case ShaderVariableType::Sampler:
    case ShaderVariableType::Image:
    case ShaderVariableType::Atomic:
    case ShaderVariableType::Unknown:
      return kInvalidShaderVariableSize;
  }

  return kInvalidShaderVariableSize;
}

namespace {
template <usize N>
void SetShaderText(ShaderText<N>& text, const schar* value, usize length) {
  COMET_ASSERT(value != nullptr, "render::SetShaderText", "value is null");
  if (length > N) {
    COMET_LOG_WARNING(LoggerType::Rendering, "render::SetShaderText",
                      "shader text is too long and will be truncated",
                      "length", length, "max_length", N);
    length = N;
  }
  Copy(text.data, value, length);
  text.data[length] = '\0';
  text.length = length;
}
}  // namespace

void SetName(ShaderFieldDescr& descr, const schar* name, usize name_len) {
  SetShaderText(descr.name, name, name_len);
}

void SetName(ShaderBindingDescr& descr, const schar* name, usize name_len) {
  SetShaderText(descr.name, name, name_len);
}

void SetName(ShaderPushConstantDescr& descr, const schar* name, usize name_len) {
  SetShaderText(descr.name, name, name_len);
}

void SetName(ShaderDefineDescr& descr, const schar* name, usize name_len) {
  SetShaderText(descr.name, name, name_len);
}

void SetValue(ShaderDefineDescr& descr, const schar* value, usize value_len) {
  SetShaderText(descr.value, value, value_len);
}

bool IsBufferBindingType(ShaderBindingType type) {
  return type == ShaderBindingType::UniformBuffer ||
         type == ShaderBindingType::StorageBuffer;
}

bool IsImageBindingType(ShaderBindingType type) {
  return type == ShaderBindingType::CombinedImageSampler ||
         type == ShaderBindingType::SampledImage ||
         type == ShaderBindingType::Sampler ||
         type == ShaderBindingType::StorageImage;
}
}  // namespace render
}  // namespace comet
