// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
////////////////////////////////////////////////////////////////////////////////

#include "prism/compiler.h"

TEST_CASE("Prism compiles valid structures", "[prism][compiler]") {
  const auto valid{
      prism::Compiler{}.Compile("// Foobar. \nstruct Foo { property f32 bar; "
                                "property bool foo; } struct Empty {}")};

  REQUIRE(valid.Succeeded());
  REQUIRE(valid.model.structures.size() == 2);
  CHECK(valid.model.structures[0].name == "Foo");

  REQUIRE(valid.model.structures[0].properties.size() == 2);
  CHECK(valid.model.structures[0].properties[0].name == "bar");
  CHECK(valid.model.structures[0].properties[0].type ==
        prism::PrimitiveType::kF32);
  CHECK(valid.model.structures[0].properties[1].type ==
        prism::PrimitiveType::kBool);
  CHECK(valid.model.structures[1].properties.empty());
}

TEST_CASE("Prism semantic model owns names", "[prism][compiler]") {
  const auto owned{[] {
    char source[]{"namespace comet.game; struct Owned { property u32 value; }"};
    return prism::Compiler{}.Compile(source);
  }()};

  REQUIRE(owned.Succeeded());
  REQUIRE(owned.model.namespace_segments.size() == 2);
  CHECK(owned.model.namespace_segments[0] == "comet");
  CHECK(owned.model.namespace_segments[1] == "game");

  REQUIRE(owned.model.structures.size() == 1);
  CHECK(owned.model.structures[0].name == "Owned");
  REQUIRE(owned.model.structures[0].properties.size() == 1);
  CHECK(owned.model.structures[0].properties[0].name == "value");
}

TEST_CASE("Prism resolves primitive types", "[prism][compiler]") {
  const auto primitives{prism::Compiler{}.Compile(
      "struct All { property bool a; property s8 b; property s16 c; "
      "property s32 d; property s64 e; property u8 f; property u16 g; "
      "property u32 h; property u64 i; property f32 j; property f64 k; }")};

  const prism::PrimitiveType expected[]{
      prism::PrimitiveType::kBool, prism::PrimitiveType::kS8,
      prism::PrimitiveType::kS16,  prism::PrimitiveType::kS32,
      prism::PrimitiveType::kS64,  prism::PrimitiveType::kU8,
      prism::PrimitiveType::kU16,  prism::PrimitiveType::kU32,
      prism::PrimitiveType::kU64,  prism::PrimitiveType::kF32,
      prism::PrimitiveType::kF64};

  REQUIRE(primitives.Succeeded());
  REQUIRE(primitives.model.structures.size() == 1);
  REQUIRE(primitives.model.structures[0].properties.size() == 11);

  for (std::size_t i{0}; i < 11; ++i) {
    CAPTURE(i);
    CHECK(primitives.model.structures[0].properties[i].type == expected[i]);
  }
}

TEST_CASE("Prism accepts empty source", "[prism][compiler]") {
  CHECK(prism::Compiler{}.Compile("").Succeeded());
}

TEST_CASE("Prism rejects invalid source", "[prism][compiler]") {
  const char* invalid_sources[]{
      "namespace comet.; struct X {}",
      "namespace ;",
      "namespace a; namespace b;",
      "struct X { property unknown x; }",
      "struct X { property u32 x; property u32 x; }",
      "struct X {} struct X {}",
      "struct X { property u32 x }",
      "struct X {",
      "struct X {} @",
      "struct bool {}",
      "struct X { property u32 f32; }",
      "struct Valid {} struct Invalid { property unknown x; }",
      "struct X { property bool property; }",
      "struct X { property u32 x; /* unterminated",
  };

  for (const char* source : invalid_sources) {
    CAPTURE(source);
    const auto invalid{prism::Compiler{}.Compile(source)};
    CHECK_FALSE(invalid.Succeeded());
    CHECK(invalid.model.structures.empty());
  }
}
