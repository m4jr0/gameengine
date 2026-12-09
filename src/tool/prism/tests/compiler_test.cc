#include "prism/compiler.h"

#include <iostream>
#include <string_view>

int main() {
  const auto result = prism::Compile(
      "// Example\nstruct Health { property f32 health; "
      "property bool alive; } struct Empty {}");
  if (!result.IsValid() || result.structures.size() != 2 ||
      result.structures[0].name != "Health" ||
      result.structures[0].fields.size() != 2 ||
      result.structures[0].fields[0].name != "health" ||
      result.structures[0].fields[0].type != prism::Primitive::F32 ||
      result.structures[0].fields[1].type != prism::Primitive::Bool ||
      !result.structures[1].fields.empty()) {
    std::cerr << "Valid definition failed\n";
    return 1;
  }
  for (std::string_view source : {
           "struct X { property unknown x; }",
           "struct X { property u32 x; property u32 x; }",
           "struct X {} struct X {}",
           "struct X { property u32 x }",
           "struct X {",
           "struct X {} @",
           "struct bool {}"}) {
    const auto invalid = prism::Compile(source);
    if (invalid.IsValid() || !invalid.structures.empty()) {
      std::cerr << "Invalid definition accepted: " << source << '\n';
      return 1;
    }
  }
  return 0;
}
