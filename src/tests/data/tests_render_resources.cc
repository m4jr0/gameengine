// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <limits>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/data/resource/material/material_resource.h"
#include "comet/data/resource/prism/prism_resource.h"

namespace comet {
namespace comettests {
namespace {
using namespace resource;

TEST_CASE(
    "Prism render resources preserve typed fields and payload ownership",
    "[comet][resource]") {
  memory::SystemAllocator scratch{};
  memory::SystemAllocator payload{};
  MaterialResource material{};
  material.id = 41;
  material.type_id = MaterialResource::kResourceTypeId;
  material.descr.shader_resource_id = ShaderResourceId{13};
  material.descr.diffuse_color = math::Vec4{.5f, .25f, .125f, 1.f};
  material.descr.normal_map.texture_resource_id = TextureResourceId{42};

  TextureResource texture{};
  texture.id = 42;
  texture.type_id = TextureResource::kResourceTypeId;
  texture.descr.size = 4;
  texture.descr.resolution = {1, 1, 0};
  texture.descr.format = render::TextureFormat::Rgba8;
  texture.descr.channel_count = 4;
  texture.data = Array<u8>{&scratch};
  texture.data.Resize(4);
  texture.data[3] = 255;

  ShaderModuleResource module{};
  module.id = 43;
  module.type_id = ShaderModuleResource::kResourceTypeId;
  module.descr.stage = render::ShaderStage::Vertex;
  module.descr.driver_type = render::DriverType::Vulkan;
  module.data = Array<u8>{&scratch};
  module.data.Resize(16);
  module.data[0] = 3;

  for (const auto mode : {CompressionMode::None, CompressionMode::Lz4}) {
    auto file{PackMaterialResource(material, mode, &scratch)};
    CHECK(file.data_size == GetMaterialResourceSize(material));
    MaterialResource loaded{};
    REQUIRE(TryUnpackMaterialResource(file, &scratch, &payload, &loaded));
    CHECK(loaded.descr.shader_resource_id == ShaderResourceId{13});
    CHECK(loaded.descr.diffuse_color == material.descr.diffuse_color);
    CHECK(loaded.descr.diffuse_map.type == render::TextureType::Diffuse);
    CHECK(loaded.descr.specular_map.type == render::TextureType::Specular);
    CHECK(loaded.descr.normal_map.type == render::TextureType::Normal);
    CHECK(loaded.descr.normal_map.texture_resource_id == texture.GetId());

    const auto reject_material{[&] {
      CHECK(PackMaterialResource(material, mode, &scratch).data.IsEmpty());
      const auto malformed{resource::internal::PackValidatedPrismValue(
          material, material.descr, mode, &scratch)};
      REQUIRE_FALSE(malformed.data.IsEmpty());
      CHECK_FALSE(
          TryUnpackMaterialResource(malformed, &scratch, &payload, &loaded));
      CHECK(loaded.descr.normal_map.texture_resource_id == texture.GetId());
      CHECK(loaded.descr.shininess == 0.0f);
      material.descr = loaded.descr;
    }};

    material.descr.shininess = -1.0f;
    reject_material();
    material.descr.diffuse_color.z = std::numeric_limits<f32>::infinity();
    reject_material();
    material.descr.normal_map.type = render::TextureType::Unknown;
    reject_material();
    material.descr.specular_map.u_repeat_mode =
        static_cast<render::TextureRepeatMode>(255);
    reject_material();

    material.descr.diffuse_map.min_filter_mode =
        render::TextureFilterMode::Unknown;
    prism::ValidationDiagnostic diagnostic{};
    CHECK_FALSE(ValidatePrism(material.descr, diagnostic));
    CHECK(diagnostic.violation.rule == prism::ValidationRule::EnumMember);
    CHECK(diagnostic.GetPath() ==
          "comet.resource.MaterialResourceDescr.diffuse_map.min_filter_mode");
    reject_material();

    file = PackTextureResource(texture, mode, &scratch);
    CHECK(file.data_size == GetTextureResourceSize(texture));
    TextureResource pixels{};
    REQUIRE(TryUnpackTextureResource(file, &scratch, &payload, &pixels));
    CHECK(pixels.descr.resolution == texture.descr.resolution);
    CHECK(pixels.descr.format == render::TextureFormat::Rgba8);
    CHECK(pixels.data.GetAllocator() == &payload);
    REQUIRE(pixels.data.GetSize() == 4);
    CHECK(pixels.data[3] == 255);

    file = PackShaderModuleResource(module, mode, &scratch);
    CHECK(file.data_size == GetShaderModuleResourceSize(module));
    ShaderModuleResource shader{};
    REQUIRE(TryUnpackShaderModuleResource(file, &scratch, &payload, &shader));
    CHECK(shader.descr.stage == render::ShaderStage::Vertex);
    CHECK(shader.descr.driver_type == render::DriverType::Vulkan);
    CHECK(shader.data.GetAllocator() == &payload);
    REQUIRE(shader.data.GetSize() == 16);
    CHECK(shader.data[0] == 3);
    file.resource_id = 99;
    CHECK_FALSE(
        TryUnpackShaderModuleResource(file, &scratch, &payload, &shader));
    CHECK(shader.GetId() == module.GetId());

    const auto reject_texture{[&] {
      CHECK(PackTextureResource(texture, mode, &scratch).data.IsEmpty());
      const auto malformed{resource::internal::PackValidatedPrismValue(
          texture, static_cast<const TextureResourceData&>(texture), mode,
          &scratch)};
      REQUIRE_FALSE(malformed.data.IsEmpty());
      const auto* previous{pixels.data.GetData()};
      CHECK_FALSE(
          TryUnpackTextureResource(malformed, &scratch, &payload, &pixels));
      CHECK(pixels.data.GetData() == previous);
      texture.descr = pixels.descr;
    }};
    ++texture.descr.size;
    reject_texture();
    texture.descr.resolution = {kU32Max, kU32Max, 0};
    reject_texture();
    texture.descr.resolution[0] = 2;
    reject_texture();
    texture.descr.channel_count = 0;
    reject_texture();

    // Both counts are valid individually. The format decides which one fits.
    texture.descr.channel_count = 3;
    CHECK_FALSE(ValidatePrism(texture.descr));
    reject_texture();

    texture.descr.format = render::TextureFormat::Rgb8;
    CHECK_FALSE(ValidatePrism(texture.descr));
    texture.descr.channel_count = 3;
    CHECK(ValidatePrism(texture.descr));
    texture.descr = pixels.descr;
    texture.descr.format = render::TextureFormat::Unknown;
    reject_texture();

    module.descr.stage = render::ShaderStage::Unknown;
    CHECK(PackShaderModuleResource(module, mode, &scratch).data.IsEmpty());
    module.descr.stage = render::ShaderStage::Vertex;
    module.descr.driver_type = static_cast<render::DriverType>(255);
    CHECK(PackShaderModuleResource(module, mode, &scratch).data.IsEmpty());
    module.descr.driver_type = render::DriverType::Vulkan;
    module.data.Resize(15);
    CHECK(PackShaderModuleResource(module, mode, &scratch).data.IsEmpty());
    const auto malformed{resource::internal::PackValidatedPrismValue(
        module, static_cast<const ShaderModuleResourceData&>(module), mode,
        &scratch)};
    REQUIRE_FALSE(malformed.data.IsEmpty());
    const auto* previous{shader.data.GetData()};
    CHECK_FALSE(
        TryUnpackShaderModuleResource(malformed, &scratch, &payload, &shader));
    CHECK(shader.data.GetData() == previous);
    // OpenGL source text has no SPIR-V word alignment requirement.
    module.descr.driver_type = render::DriverType::OpenGl;
    CHECK_FALSE(
        PackShaderModuleResource(module, mode, &scratch).data.IsEmpty());
    module.descr = shader.descr;
    module.data.Resize(16);
  }
}
}  // namespace
}  // namespace comettests
}  // namespace comet
