#include "prism/compiler.h"

#include <cstdio>

bool TestFrontend();

int main() {
  if (!TestFrontend()) {
    std::fputs("Frontend tests failed\n", stderr);
    return 1;
  }
  const auto valid{prism::Compiler{}.Compile(
      "// Example\nstruct Health { property f32 health; "
      "property bool alive; } struct Empty {}")};
  if (!valid.Succeeded() || valid.model.structures.GetSize() != 2 ||
      !valid.model.structures[0].name.Equals("Health") ||
      valid.model.structures[0].properties.GetSize() != 2 ||
      !valid.model.structures[0].properties[0].name.Equals("health") ||
      valid.model.structures[0].properties[0].type !=
          prism::PrimitiveType::kF32 ||
      valid.model.structures[0].properties[1].type !=
          prism::PrimitiveType::kBool ||
      !valid.model.structures[1].properties.IsEmpty()) {
    std::fputs("Valid definitions failed\n", stderr);
    return 1;
  }
  const auto owned{[] {
    char source[]{"struct Owned { property u32 value; }"};
    return prism::Compiler{}.Compile(source);
  }()};
  if (!owned.Succeeded() || owned.model.structures.GetSize() != 1 ||
      !owned.model.structures[0].name.Equals("Owned") ||
      !owned.model.structures[0].properties[0].name.Equals("value")) return 1;

  const auto primitives{prism::Compiler{}.Compile(
      "struct All { property bool a; property s8 b; property s16 c; "
      "property s32 d; property s64 e; property u8 f; property u16 g; "
      "property u32 h; property u64 i; property f32 j; property f64 k; }")};
  const prism::PrimitiveType expected[]{
      prism::PrimitiveType::kBool, prism::PrimitiveType::kS8,
      prism::PrimitiveType::kS16, prism::PrimitiveType::kS32,
      prism::PrimitiveType::kS64, prism::PrimitiveType::kU8,
      prism::PrimitiveType::kU16, prism::PrimitiveType::kU32,
      prism::PrimitiveType::kU64, prism::PrimitiveType::kF32,
      prism::PrimitiveType::kF64};
  if (!primitives.Succeeded() || primitives.model.structures.GetSize() != 1 ||
      primitives.model.structures[0].properties.GetSize() != 11) return 1;
  for (prism::Size i{0}; i < 11; ++i) {
    if (primitives.model.structures[0].properties[i].type != expected[i])
      return 1;
  }
  if (!prism::Compiler{}.Compile("").Succeeded()) return 1;

  const char* invalid_sources[]{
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
    if (invalid.Succeeded() || !invalid.model.structures.IsEmpty()) {
      std::fprintf(stderr, "Invalid source accepted: %s\n", source);
      return 1;
    }
  }
  return 0;
}
