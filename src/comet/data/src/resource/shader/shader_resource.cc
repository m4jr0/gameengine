// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/shader/shader_resource.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/id/string_id.h"
#include "comet/core/string/c_string.h"
#include "comet/data/resource/prism/prism_resource.h"

namespace comet {
namespace resource {
const ShaderResource::TypeId ShaderResource::kResourceTypeId{
    COMET_STRING_ID(kResourceTypeName.data())};

ShaderResource::Id ShaderResource::GetId() const noexcept { return Id{id}; }

usize GetSizeFromDescr(const ShaderResourceDescr& descr) {
  usize size{0};
  return serialization::GetSerializedSize(descr, size) ? size : 0;
}

const schar** GetActiveShaderEngineDefines(usize& count) {
  static const schar* kActiveDefines[]{
#ifdef COMET_VALIDATION_DEBUG_PRINTF_EXT
      "COMET_VALIDATION_DEBUG_PRINTF_EXT",
#endif  // COMET_VALIDATION_DEBUG_PRINTF_EXT
#ifdef COMET_DEBUG_RENDERING
      "COMET_DEBUG_RENDERING",
#endif  // COMET_DEBUG_RENDERING
      nullptr};

  usize actual_count{0};
  while (kActiveDefines[actual_count] != nullptr) {
    ++actual_count;
  }

  count = actual_count;
  return kActiveDefines;
}

bool IsShaderEngineDefineSet(
    const schar* engine_define, usize engine_define_len) {
  usize count{0};
  const auto** active_defines{GetActiveShaderEngineDefines(count)};

  for (usize i{0}; i < count; ++i) {
    const auto* define{active_defines[i]};

    if (AreStringsEqual(
            define, GetLength(define), engine_define, engine_define_len)) {
      return true;
    }
  }

  return false;
}

ResourceFile PackShaderResource(
    const ShaderResource& resource, CompressionMode compression_mode,
    memory::Allocator* allocator) {
  return PackPrismValue(
      resource, resource.descr, compression_mode, allocator);
}

bool TryUnpackShaderResource(
    const ResourceFile& file, memory::Allocator* allocator,
    ShaderResource* resource) {
  if (!resource) return false;

  // A shader name always occupies 64 inline bytes plus its length in RAM.
  // An empty name stores only the u64 length on disk. Allow room for the
  // enclosing descriptors and alignment while bounding nested allocations.
  constexpr usize kStorageFactor{16};
  return TryUnpackPrismValue(
      file, allocator, allocator, &ShaderResource::descr,
      *resource, GetPrismRecordLimits(file, kUSizeMax, kStorageFactor));
}
}  // namespace resource
}  // namespace comet
