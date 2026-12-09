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
  const char* invalid_sources[]{
      "struct X { property unknown x; }",
      "struct X { property u32 x; property u32 x; }",
      "struct X {} struct X {}",
      "struct X { property u32 x }",
      "struct X {",
      "struct X {} @",
      "struct bool {}",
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
