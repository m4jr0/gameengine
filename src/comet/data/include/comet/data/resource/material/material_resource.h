// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_MATERIAL_MATERIAL_RESOURCE_H_
#define COMET_DATA_RESOURCE_MATERIAL_MATERIAL_RESOURCE_H_

#include "comet/core/essentials.h"
#include "comet/core/math/vector.h"
#include "comet/core/string/tstring.h"
#include "comet/data/resource/common.h"
#include "comet/data/resource/material/material_data.h"
#include "comet/data/resource/resource.h"
#include "comet/data/resource/resource_file.h"
#include "comet/data/resource/shader/shader_resource.h"
#include "comet/data/resource/texture/texture_resource.h"

namespace comet {
namespace resource {
struct MaterialResourceTag {};

using MaterialResourceId = ResourceIdT<MaterialResourceTag>;

[[nodiscard]] MaterialResourceId GenerateMaterialId(
    const schar* qualified_name);
[[nodiscard]] MaterialResourceId GenerateMaterialId(
    const wchar* qualified_name);
[[nodiscard]] MaterialResourceId GenerateMaterialId(
    CTStringView qualified_name);

[[nodiscard]] MaterialResourceId GenerateQualifiedMaterialId(
    CTStringView file_path, const schar* material_name, u32 material_index);

struct MaterialResource : Resource {
  using Id = MaterialResourceId;
  using TypeId = ResourceTypeId;
  using TypeName = ResourceTypeName;

  static constexpr TypeName kResourceTypeName{"material"};
  static const TypeId kResourceTypeId;

  MaterialResourceDescr descr{
      .diffuse_map = {.type = render::TextureType::Diffuse},
      .specular_map = {.type = render::TextureType::Specular},
      .normal_map = {.type = render::TextureType::Normal},
  };

  [[nodiscard]] Id GetId() const noexcept;
};

[[nodiscard]] inline constexpr MaterialResource::Id
GetDefaultMaterialId() noexcept {
  return MaterialResource::Id{kFallbackRawResourceId};
}

[[nodiscard]] usize GetMaterialResourceSize(const MaterialResource& resource);

// Format-only packing; the caller owns the allocator and resulting buffers.
[[nodiscard]] ResourceFile PackMaterialResource(
    const MaterialResource& resource, CompressionMode compression_mode,
    memory::Allocator* allocator);
[[nodiscard]] bool TryUnpackMaterialResource(
    const ResourceFile& file, memory::Allocator* scratch_allocator,
    memory::Allocator* payload_allocator, MaterialResource* resource);
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_MATERIAL_MATERIAL_RESOURCE_H_
