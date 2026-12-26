// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/data/render/utils/shader_utils.h"
#include "comet/data/resource/shader/shader_resource.h"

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
  binding.stages = render::kShaderStageFlagBitsVertex;
  binding.set = 3;
  binding.fields = Array<render::ShaderFieldDescr>{&allocator};
  binding.fields.EmplaceLast().array_count = 3;
  descr.push_constants = Array<render::ShaderPushConstantDescr>{&allocator};
  auto& push{descr.push_constants.EmplaceLast()};
  push.fields = Array<render::ShaderFieldDescr>{&allocator};
  push.fields.EmplaceLast().array_count = 9;

  for (const auto mode : {CompressionMode::None, CompressionMode::Lz4}) {
    auto file{PackShaderResource(shader, mode, &allocator)};
    ShaderResource decoded{};
    REQUIRE(TryUnpackShaderResource(file, &allocator, &decoded));
    CHECK(decoded.descr.defines[0].name.data[0] == 'X');
    CHECK(decoded.descr.defines[0].value.data[0] == '1');
    CHECK(decoded.descr.rasterizer.cull_mode == render::CullMode::Front);
    CHECK(decoded.descr.topology == render::PrimitiveTopology::Triangles);
    CHECK(
        decoded.descr.bindings[0].stages == render::kShaderStageFlagBitsVertex);
    CHECK(decoded.descr.bindings[0].set == 3);
    CHECK(decoded.descr.bindings[0].name.length == 6);
    CHECK(decoded.descr.bindings[0].name.data[6] == '\0');
    CHECK(decoded.descr.bindings[0].fields[0].array_count == 3);
    CHECK(decoded.descr.push_constants[0].fields[0].array_count == 9);
    file.descr.Resize(--file.packed_descr_size);
    if (mode == CompressionMode::None) --file.descr_size;
    CHECK_FALSE(TryUnpackShaderResource(file, &allocator, &decoded));
    CHECK(decoded.descr.push_constants[0].fields[0].array_count == 9);
  }
  define.name.length = sizeof(define.name.data);
  CHECK(GetSizeFromDescr(descr) == 0);
}
