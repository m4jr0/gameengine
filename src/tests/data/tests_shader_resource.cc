// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/core/serialization/string_serialization.h"
#include "comet/core/string/fixed_text.h"
#include "comet/data/render/utils/shader_utils.h"
#include "comet/data/resource/prism/prism_resource.h"
#include "comet/data/resource/shader/shader_resource.h"

TEST_CASE(
    "Fixed text preserves code units and bounds the terminator",
    "[comet][resource]") {
  using namespace comet;
  FixedTText<3> native{};
  CHECK_FALSE(native.Assign(COMET_TCHAR("abcd"), 4));
  CHECK(native.length == 3);
  CHECK(native.data[3] == COMET_TCHAR('\0'));
  CHECK(native.Assign(nullptr, 0));
  CHECK(native.data[0] == COMET_TCHAR('\0'));

  FixedWText<2> wide{};
  REQUIRE(wide.Assign(L"\u00e9", 1));
  u8 bytes[32]{};
  serialization::BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(serialization::Serialize(writer, wide));
  CHECK(writer.GetOffset() == sizeof(u64) + 2);
  serialization::BinaryReader reader{bytes, writer.GetOffset()};
  FixedText<2> narrow{};
  REQUIRE(serialization::DeserializeExact(reader, narrow));
  CHECK(narrow.length == 2);
  CHECK(static_cast<u8>(narrow.data[0]) == 0xc3);
  CHECK(static_cast<u8>(narrow.data[1]) == 0xa9);
  CHECK(narrow.data[2] == '\0');

  serialization::BinaryReader wide_reader{bytes, writer.GetOffset()};
  FixedWText<1> decoded{};
  REQUIRE(serialization::DeserializeExact(wide_reader, decoded));
  CHECK(decoded.data[0] == L'\u00e9');
  CHECK(decoded.data[1] == L'\0');
  serialization::BinaryReader short_reader{bytes, writer.GetOffset()};
  FixedText<1> short_text{};
  CHECK_FALSE(serialization::DeserializeExact(short_reader, short_text));
}

TEST_CASE(
    "Shader descriptors bound nested fields and text", "[comet][resource]") {
  using namespace comet;
  using namespace resource;
  memory::SystemAllocator allocator{};
  ShaderResource shader{};
  shader.id = 42;
  shader.type_id = ShaderResource::kResourceTypeId;
  auto& descr{shader.descr};
  descr.shader_module_resource_ids = Array<ShaderModuleResourceId>{&allocator};
  descr.shader_module_resource_ids.EmplaceLast(ShaderModuleResourceId{32});
  descr.defines = Array<render::ShaderDefineDescr>{&allocator};
  auto& define{descr.defines.EmplaceLast()};
  render::SetName(define, "X", 1);
  render::SetValue(define, "1", 1);
  CHECK(descr.depth_stencil.compare_op == render::CompareOp::Less);
  descr.rasterizer.cull_mode = render::CullMode::Front;
  descr.topology = render::PrimitiveTopology::Triangles;
  descr.bindings = Array<render::ShaderBindingDescr>{&allocator};
  auto& binding{descr.bindings.EmplaceLast()};
  render::SetName(binding, "camera", 6);
  binding.stages = render::ShaderStageFlags::Vertex;
  binding.set = 3;
  binding.fields = Array<render::ShaderFieldDescr>{&allocator};
  auto& field{binding.fields.EmplaceLast()};
  render::SetName(field, "view", 4);
  field.type = render::ShaderVariableType::Mat4x4;
  field.array_count = 3;
  descr.push_constants = Array<render::ShaderPushConstantDescr>{&allocator};
  auto& push{descr.push_constants.EmplaceLast()};
  render::SetName(push, "draw", 4);
  push.stages = render::ShaderStageFlags::Vertex;
  push.fields = Array<render::ShaderFieldDescr>{&allocator};
  auto& push_field{push.fields.EmplaceLast()};
  render::SetName(push_field, "index", 5);
  push_field.type = render::ShaderVariableType::U32;
  push_field.array_count = 9;

  for (const auto mode : {CompressionMode::None, CompressionMode::Lz4}) {
    auto file{PackShaderResource(shader, mode, &allocator)};
    ShaderResource decoded{};
    REQUIRE(TryUnpackShaderResource(file, &allocator, &decoded));
    CHECK(decoded.descr.defines[0].name.data[0] == 'X');
    CHECK(decoded.descr.defines[0].value.data[0] == '1');
    CHECK(decoded.descr.rasterizer.cull_mode == render::CullMode::Front);
    CHECK(decoded.descr.topology == render::PrimitiveTopology::Triangles);
    CHECK(decoded.descr.bindings[0].stages == render::ShaderStageFlags::Vertex);
    CHECK(decoded.descr.bindings[0].set == 3);
    CHECK(decoded.descr.bindings[0].name.length == 6);
    CHECK(decoded.descr.bindings[0].name.data[6] == '\0');
    CHECK(decoded.descr.bindings[0].fields[0].array_count == 3);
    CHECK(decoded.descr.push_constants[0].fields[0].array_count == 9);
    // A sampler can omit its memory layout. Unknown field types are invalid.
    field.type = render::ShaderVariableType::Unknown;
    prism::ValidationDiagnostic diagnostic{};
    CHECK_FALSE(ValidatePrism(descr, diagnostic));
    CHECK(diagnostic.GetPath() ==
          "comet.resource.ShaderResourceDescr.bindings[0].fields[0].type");
    CHECK(PackShaderResource(shader, mode, &allocator).data.IsEmpty());
    const auto invalid{resource::internal::PackValidatedPrismValue(
        shader, descr, mode, &allocator)};
    REQUIRE_FALSE(invalid.data.IsEmpty());
    const auto* previous{decoded.descr.bindings.GetData()};
    CHECK_FALSE(TryUnpackShaderResource(invalid, &allocator, &decoded));
    CHECK(decoded.descr.bindings.GetData() == previous);
    field.type = render::ShaderVariableType::Mat4x4;

    binding.descriptor_count = 0;
    CHECK_FALSE(ValidatePrism(descr));
    binding.descriptor_count = 1;
    push.stages =
        render::ShaderStageFlags::Vertex | render::ShaderStageFlags::Fragment;
    CHECK(ValidatePrism(descr));
    push.stages = render::ShaderStageFlags::None;
    CHECK_FALSE(ValidatePrism(descr));
    push.stages = static_cast<render::ShaderStageFlags>(8);
    CHECK_FALSE(ValidatePrism(descr));
    push.stages = render::ShaderStageFlags::Vertex;
    push_field.array_count = 0;
    CHECK_FALSE(ValidatePrism(descr));
    push_field.array_count = 9;
    descr.depth_stencil.compare_op = render::CompareOp::Unknown;
    CHECK_FALSE(ValidatePrism(descr));
    descr.depth_stencil.compare_op = render::CompareOp::Less;
    REQUIRE(ValidatePrism(descr));

    file.descr.Resize(--file.packed_descr_size);
    if (mode == CompressionMode::None) --file.descr_size;
    CHECK_FALSE(TryUnpackShaderResource(file, &allocator, &decoded));
    CHECK(decoded.descr.push_constants[0].fields[0].array_count == 9);
  }
  define.name.length = sizeof(define.name.data);
  CHECK(GetSizeFromDescr(descr) == 0);
}
