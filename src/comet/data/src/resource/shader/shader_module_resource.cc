// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/shader/shader_module_resource.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/id/string_id.h"
#include "comet/data/resource/prism/prism_resource.h"

namespace comet {
namespace resource {
const ShaderModuleResource::TypeId ShaderModuleResource::kResourceTypeId{
    COMET_STRING_ID(kResourceTypeName.data())};

ShaderModuleResource::Id ShaderModuleResource::GetId() const noexcept {
  return Id{id};
}

namespace {
bool ValidateShaderModule(const ShaderModuleResource& module) {
  const auto stage{module.descr.stage};
  if (stage != render::ShaderStage::Compute &&
      stage != render::ShaderStage::Vertex &&
      stage != render::ShaderStage::Fragment) {
    return false;
  }

  const auto size{module.data.GetSize()};
  if (!size) return false;

  switch (module.descr.driver_type) {
    case render::DriverType::Vulkan:
      return size % sizeof(u32) == 0;
    case render::DriverType::OpenGl:
      return size <= static_cast<usize>(kS32Max);
    default:
      return false;
  }
}
}  // namespace

usize GetShaderModuleResourceSize(const ShaderModuleResource& resource) {
  return internal::RecordSize(
      resource, static_cast<const ShaderModuleResourceData&>(resource));
}

ResourceFile PackShaderModuleResource(
    const ShaderModuleResource& resource, CompressionMode compression_mode,
    memory::Allocator* allocator) {
  if (!ValidateShaderModule(resource)) return {};
  return PackPrismValue(
      resource, static_cast<const ShaderModuleResourceData&>(resource),
      compression_mode, allocator);
}

bool TryUnpackShaderModuleResource(
    const ResourceFile& file, memory::Allocator* scratch_allocator,
    memory::Allocator* payload_allocator, ShaderModuleResource* resource) {
  if (!resource) return false;

  ShaderModuleResource decoded{};
  if (!internal::TryReadPrismValue(
          file, scratch_allocator, payload_allocator, decoded,
          static_cast<ShaderModuleResourceData&>(decoded),
          {.storage = file.data_size, .elements = file.data_size})) {
    return false;
  }

  if (!ValidateShaderModule(decoded)) return false;

  *resource = std::move(decoded);
  return true;
}
}  // namespace resource
}  // namespace comet
