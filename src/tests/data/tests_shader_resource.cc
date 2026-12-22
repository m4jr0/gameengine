// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "catch2/catch_test_macros.hpp"
#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/data/resource/shader/shader_resource.h"

TEST_CASE("Shader descriptors bound nested fields and text",
          "[comet][resource]") {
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
  define.name[0] = 'X';
  define.name_len = 1;
  descr.bindings = Array<render::ShaderBindingDescr>{&allocator};
  auto& binding{descr.bindings.EmplaceLast()};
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
    CHECK(decoded.descr.defines[0].name[0] == 'X');
    CHECK(decoded.descr.bindings[0].fields[0].array_count == 3);
    CHECK(decoded.descr.push_constants[0].fields[0].array_count == 9);
    file.descr.Resize(--file.packed_descr_size);
    if (mode == CompressionMode::None) --file.descr_size;
    CHECK_FALSE(TryUnpackShaderResource(file, &allocator, &decoded));
    CHECK(decoded.descr.push_constants[0].fields[0].array_count == 9);
  }
  define.name_len = sizeof(define.name);
  CHECK(GetSizeFromDescr(descr) == 0);
}
