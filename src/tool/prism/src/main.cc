// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/compiler.h"

namespace {
void PrintUsage() {
  std::puts("Usage: prismc -i <file.prism> [-h]");
  std::puts("  -i, --input    Definition file to validate");
  std::puts("  -h, --help     Show this help");
}

const char* ReadInput(int argc, char** argv, bool& show_help) {
  if (argc == 2) {
    const std::string_view option{argv[1]};
    if (option == "-h" || option == "--help") show_help = true;
  }
  if (argc == 3) {
    const std::string_view option{argv[1]};
    if (option == "-i" || option == "--input") return argv[2];
  }
  return nullptr;
}
}  // namespace

int main(int argc, char** argv) {
  bool show_help{false};
  const char* input_path{ReadInput(argc, argv, show_help)};
  if (show_help) {
    PrintUsage();
    return EXIT_SUCCESS;
  }
  if (input_path == nullptr || *input_path == '\0') {
    PrintUsage();
    return EXIT_FAILURE;
  }

  std::ifstream file{input_path, std::ios::binary};
  if (!file) {
    std::fprintf(stderr, "Cannot open %s\n", input_path);
    return EXIT_FAILURE;
  }
  std::string content;
  char buffer[4096];
  while (file.read(buffer, sizeof(buffer))) {
    content.append(buffer, sizeof(buffer));
  }
  content.append(buffer, static_cast<std::size_t>(file.gcount()));
  if (file.bad() || !file.eof()) {
    std::fprintf(stderr, "Cannot read %s\n", input_path);
    return EXIT_FAILURE;
  }

  const auto result{prism::Compiler{}.Compile(content)};
  for (const auto& diagnostic : result.diagnostics) {
    std::fprintf(stderr, "%s:%zu:%zu: %s\n", input_path,
                 diagnostic.span.start.line, diagnostic.span.start.column,
                 diagnostic.message);
  }
  return result.Succeeded() ? EXIT_SUCCESS : EXIT_FAILURE;
}
