// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_TEXTURE_TEXTURE_RESOURCE_H_
#define COMET_DATA_RESOURCE_TEXTURE_TEXTURE_RESOURCE_H_

#include "comet/core/container/array.h"
#include "comet/core/essentials.h"
#include "comet/data/render/texture.h"
#include "comet/data/resource/resource.h"
#include "comet/data/resource/resource_file.h"
#include "comet/data/resource/resource_id.h"

namespace comet {
namespace resource {
struct TextureResourceTag {};

using TextureResourceId = ResourceIdT<TextureResourceTag>;

inline constexpr TextureResourceId kDefaultDiffuseTextureId{1};
inline constexpr TextureResourceId kDefaultSpecularTextureId{2};
inline constexpr TextureResourceId kDefaultNormalTextureId{3};

TextureResourceId GetDefaultTextureFromType(render::TextureType texture_type);

struct TextureResourceDescr {
  u64 size{0};
  render::TextureFormat format{render::TextureFormat::Unknown};
  u32 resolution[3]{0, 0, 0};
  u8 channel_count{0};
};

struct TextureResource : Resource {
  using Id = TextureResourceId;
  using TypeId = ResourceTypeId;
  using TypeName = ResourceTypeName;

  static constexpr TypeName kResourceTypeName{"texture"};
  static const TypeId kResourceTypeId;

  TextureResourceDescr descr{};
  Array<u8> data{};

  [[nodiscard]] Id GetId() const noexcept;
};

usize GetTextureResourceSize(const TextureResource& resource);
ResourceFile PackTextureResource(const TextureResource& resource,
                                 CompressionMode compression_mode,
                                 memory::Allocator* allocator);

void UnpackTextureResource(const ResourceFile& file,
                           memory::Allocator* scratch_allocator,
                           memory::Allocator* payload_allocator,
                           TextureResource* resource);
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_TEXTURE_TEXTURE_RESOURCE_H_
