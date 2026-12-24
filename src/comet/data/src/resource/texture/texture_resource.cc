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
#include "comet/data/resource/prism/prism_resource.h"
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
  return internal::RecordSize(
      resource, static_cast<const TextureResourceData&>(resource));
}

ResourceFile PackTextureResource(
    const TextureResource& resource, CompressionMode compression_mode,
    memory::Allocator* allocator) {
  if (resource.data.IsEmpty() || resource.descr.size != resource.data.GetSize())
    return {};
  return internal::PackPrismValue(
      resource, static_cast<const TextureResourceData&>(resource), allocator,
      compression_mode);
}

bool TryUnpackTextureResource(
    const ResourceFile& file, memory::Allocator* scratch_allocator,
    memory::Allocator* payload_allocator, TextureResource* resource) {
  if (!resource) return false;
  TextureResource decoded{};
  if (!internal::TryReadPrismValue(
          file, scratch_allocator, payload_allocator, decoded,
          static_cast<TextureResourceData&>(decoded),
          {.storage = file.data_size, .elements = file.data_size}))
    return false;
  if (decoded.data.IsEmpty() || decoded.descr.size != decoded.data.GetSize())
    return false;
  *resource = std::move(decoded);
  return true;
}
}  // namespace resource
}  // namespace comet
