// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <cstddef>
#include <cstdio>
#include <cstdlib>
////////////////////////////////////////////////////////////////////////////////

#include "prism/compiler.h"

bool TestFrontend();
bool TestGenerator();

int main() {
  if (!TestFrontend() || !TestGenerator()) {
    std::fputs("Frontend tests failed\n", stderr);
    return EXIT_FAILURE;
  }

  const auto valid{prism::Compiler{}.Compile(
      "// Example\nstruct Health { property f32 health; "
      "property bool alive; } struct Empty {}")};

  if (!valid.Succeeded() || valid.model.structures.size() != 2 ||
      valid.model.structures[0].name != "Health" ||
      valid.model.structures[0].properties.size() != 2 ||
      valid.model.structures[0].properties[0].name != "health" ||
      valid.model.structures[0].properties[0].type !=
          prism::PrimitiveType::kF32 ||
      valid.model.structures[0].properties[1].type !=
          prism::PrimitiveType::kBool ||
      !valid.model.structures[1].properties.empty()) {
    std::fputs("Valid definitions failed\n", stderr);
    return EXIT_FAILURE;
  }

  const auto owned{[] {
    char source[]{"namespace comet.game; struct Owned { property u32 value; }"};
    return prism::Compiler{}.Compile(source);
  }()};

  if (!owned.Succeeded() || owned.model.namespace_segments.size() != 2 ||
      owned.model.namespace_segments[0] != "comet" ||
      owned.model.namespace_segments[1] != "game" ||
      owned.model.structures.size() != 1 ||
      !(owned.model.structures[0].name == "Owned") ||
      !(owned.model.structures[0].properties[0].name == "value"))
    return EXIT_FAILURE;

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

  if (!primitives.Succeeded() || primitives.model.structures.size() != 1 ||
      primitives.model.structures[0].properties.size() != 11)
    return EXIT_FAILURE;

  for (std::size_t i{0}; i < 11; ++i) {
    if (primitives.model.structures[0].properties[i].type != expected[i])
      return EXIT_FAILURE;
  }

  if (!prism::Compiler{}.Compile("").Succeeded()) return EXIT_FAILURE;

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
    const auto invalid{prism::Compiler{}.Compile(source)};

    if (invalid.Succeeded() || !invalid.model.structures.empty()) {
      std::fprintf(stderr, "Invalid source accepted: %s\n", source);
      return EXIT_FAILURE;
    }
  }

  return EXIT_SUCCESS;
}
