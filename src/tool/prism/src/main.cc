#include "prism/compiler.h"

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: prismc <definition.prism>\n";
    return 1;
  }
  std::ifstream input{argv[1], std::ios::binary};
  if (!input) {
    std::cerr << "Cannot open " << argv[1] << '\n';
    return 1;
  }
  const std::string source{std::istreambuf_iterator<char>{input},
                           std::istreambuf_iterator<char>{}};
  if (input.bad()) {
    std::cerr << "Cannot read " << argv[1] << '\n';
    return 1;
  }
  const auto result = prism::Compile(source);
  for (const auto& diagnostic : result.diagnostics) {
    std::cerr << argv[1] << ": byte " << diagnostic.offset << ": "
              << diagnostic.message << '\n';
  }
  return result.IsValid() ? 0 : 1;
}
