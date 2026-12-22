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
#include "comet/core/memory/memory_utils.h"

namespace comet {
namespace resource {
const ShaderModuleResource::TypeId ShaderModuleResource::kResourceTypeId{
    COMET_STRING_ID(kResourceTypeName.data())};

ShaderModuleResource::Id ShaderModuleResource::GetId() const noexcept {
  return Id{id};
}

usize GetShaderModuleResourceSize(const ShaderModuleResource& resource) {
  return sizeof(RawResourceId) + sizeof(ResourceTypeId) +
         resource.data.GetSize();
}

ResourceFile PackShaderModuleResource(const ShaderModuleResource& resource,
                                      CompressionMode compression_mode,
                                      memory::Allocator* allocator) {
  COMET_ASSERT(allocator != nullptr, "resource::PackShaderModuleResource",
               "allocator is null");
  COMET_ASSERT(resource.type_id == ShaderModuleResource::kResourceTypeId,
               "ShaderModuleResourceHandler::Pack",
               "shader module resource type id is invalid", "resource_type_id",
               resource.type_id, "expected_type_id",
               ShaderModuleResource::kResourceTypeId);

  ResourceFile file{};
  file.resource_id = resource.id;
  file.resource_type_id = ShaderModuleResource::kResourceTypeId;
  file.compression_mode = compression_mode;
  file.descr = Array<u8>{allocator};
  file.data = Array<u8>{allocator};

  constexpr auto kResourceIdSize{sizeof(RawResourceId)};
  constexpr auto kResourceTypeIdSize{sizeof(ResourceTypeId)};
  const auto data_size{resource.data.GetSize()};
  Array<u8> data{allocator};
  data.Resize(GetShaderModuleResourceSize(resource));
  usize cursor{0};
  auto* buffer{data.GetData()};

  memory::CopyMemory(&buffer[cursor], &resource.id, kResourceIdSize);
  cursor += kResourceIdSize;

  memory::CopyMemory(&buffer[cursor], &resource.type_id, kResourceTypeIdSize);
  cursor += kResourceTypeIdSize;

  memory::CopyMemory(&buffer[cursor], resource.data.GetData(), data_size);
  cursor += data_size;

  COMET_ASSERT(cursor == data.GetSize(), "ShaderModuleResourceHandler::Pack",
               "packed shader module size mismatch", "cursor", cursor,
               "data_size", data.GetSize());

  if (!TryPackResourceBlocks(file, resource.descr, data)) return {};
  return file;
}

bool TryUnpackShaderModuleResource(const ResourceFile& file,
                                   memory::Allocator* scratch_allocator,
                                   memory::Allocator* payload_allocator,
                                   ShaderModuleResource* resource) {
  if (!resource ||
      !scratch_allocator ||
      !payload_allocator ||
      file.resource_type_id != ShaderModuleResource::kResourceTypeId)
    return false;
  ShaderModuleResource decoded{};
  ResourcePayload data{scratch_allocator};
  constexpr usize kHeaderSize{sizeof(RawResourceId) + sizeof(ResourceTypeId)};
  if (!TryReadResourceDescriptor(file, decoded.descr)) return false;
  if (!data.TryRead(file) || !TryReadResourceIdentity(file, data, decoded.id))
    return false;
  decoded.type_id = file.resource_type_id;
  const auto size{data.GetSize() - kHeaderSize};
  if (!size) return false;
  decoded.data = Array<u8>{payload_allocator};
  decoded.data.Resize(size);
  memory::CopyMemory(decoded.data.GetData(), data.GetData() + kHeaderSize,
                     size);
  *resource = std::move(decoded);
  return true;
}
}  // namespace resource
}  // namespace comet
