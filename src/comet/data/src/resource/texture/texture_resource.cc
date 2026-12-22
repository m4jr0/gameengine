// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/texture/texture_resource.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/id/string_id.h"
#include "comet/core/memory/memory_utils.h"
#include "comet/core/type_trait.h"
#include "comet/data/render/label/texture_label.h"

namespace comet {
namespace resource {
const TextureResource::TypeId TextureResource::kResourceTypeId{
    COMET_STRING_ID(TextureResource::kResourceTypeName.data())};

TextureResource::Id TextureResource::GetId() const noexcept { return Id{id}; }

TextureResourceId GetDefaultTextureFromType(render::TextureType texture_type) {
  switch (texture_type) {
    case render::TextureType::Diffuse:
      return kDefaultDiffuseTextureId;
    case render::TextureType::Specular:
      return kDefaultSpecularTextureId;
    case render::TextureType::Normal:
      return kDefaultNormalTextureId;
    default:
      COMET_ASSERT(false, "texture_resource::GetDefaultTextureFromType",
                   "unsupported texture type", "texture_type",
                   render::GetTextureTypeLabel(texture_type),
                   "texture_type_value", ToUnderlying(texture_type));
      return TextureResourceId{kFallbackRawResourceId};
  }
}

usize GetTextureResourceSize(const TextureResource& resource) {
  return sizeof(RawResourceId) + sizeof(ResourceTypeId) +
         resource.data.GetSize();
}

ResourceFile PackTextureResource(const TextureResource& resource,
                                 CompressionMode compression_mode,
                                 memory::Allocator* allocator) {
  COMET_ASSERT(allocator != nullptr, "resource::PackTextureResource",
               "allocator is null");
  COMET_ASSERT(resource.type_id == TextureResource::kResourceTypeId,
               "TextureResourceHandler::Pack",
               "texture resource type id is invalid", "resource_type_id",
               resource.type_id, "expected_type_id",
               TextureResource::kResourceTypeId);

  ResourceFile file{};
  file.resource_id = resource.id;
  file.resource_type_id = TextureResource::kResourceTypeId;
  file.compression_mode = compression_mode;
  file.descr = Array<u8>{allocator};
  file.data = Array<u8>{allocator};

  constexpr auto kResourceIdSize{sizeof(RawResourceId)};
  constexpr auto kResourceTypeIdSize{sizeof(ResourceTypeId)};
  const auto data_size{resource.data.GetSize()};

  Array<u8> data{allocator};
  data.Resize(GetTextureResourceSize(resource));

  usize cursor{0};
  auto* buffer{data.GetData()};

  memory::CopyMemory(&buffer[cursor], &resource.id, kResourceIdSize);
  cursor += kResourceIdSize;

  memory::CopyMemory(&buffer[cursor], &resource.type_id, kResourceTypeIdSize);
  cursor += kResourceTypeIdSize;

  memory::CopyMemory(&buffer[cursor], resource.data.GetData(), data_size);
  cursor += data_size;

  COMET_ASSERT(cursor == data.GetSize(), "TextureResourceHandler::Pack",
               "packed texture size mismatch", "cursor", cursor, "data_size",
               data.GetSize());

  if (!TryPackResourceBlocks(file, resource.descr, data)) return {};
  return file;
}

bool TryUnpackTextureResource(const ResourceFile& file,
                              memory::Allocator* scratch_allocator,
                              memory::Allocator* payload_allocator,
                              TextureResource* resource) {
  if (!resource ||
      !scratch_allocator ||
      !payload_allocator ||
      file.resource_type_id != TextureResource::kResourceTypeId)
    return false;
  TextureResource decoded{};
  ResourcePayload data{scratch_allocator};
  constexpr usize kHeaderSize{sizeof(RawResourceId) + sizeof(ResourceTypeId)};
  if (!TryReadResourceDescriptor(file, decoded.descr)) return false;
  if (!data.TryRead(file) || !TryReadResourceIdentity(file, data, decoded.id))
    return false;
  decoded.type_id = file.resource_type_id;
  const auto size{data.GetSize() - kHeaderSize};
  if (!size || decoded.descr.size != size) return false;
  decoded.data = Array<u8>{payload_allocator};
  decoded.data.Resize(size);
  memory::CopyMemory(decoded.data.GetData(), data.GetData() + kHeaderSize,
                     size);
  *resource = std::move(decoded);
  return true;
}
}  // namespace resource
}  // namespace comet
