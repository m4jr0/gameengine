#include "prism/compiler.h"

#include <cstdio>
#include <cstdlib>

#ifdef PRISM_WITH_COMET_COMMAND_LINE
#include "comet/core/command_line/command_line.h"
#endif

namespace {
void PrintUsage() {
  std::puts("Usage: prismc -i <file.prism> [-h]");
  std::puts("  -i, --input    Definition file to validate");
  std::puts("  -h, --help     Show this help");
}

#ifndef PRISM_WITH_COMET_COMMAND_LINE
bool Equal(const char* first, const char* second) {
  while (*first != '\0' && *second != '\0' && *first == *second) {
    ++first;
    ++second;
  }
  return *first == *second;
}
#endif

const char* ReadInput(int argc, char** argv, bool& show_help) {
#ifdef PRISM_WITH_COMET_COMMAND_LINE
  comet::command_line::Option options[]{
      {.name = "help", .takes_value = false, .short_name = 'h'},
      {.name = "input", .takes_value = true, .short_name = 'i'},
  };
  const auto result{comet::command_line::Parse(argc, argv, options, 2)};
  if (result != comet::command_line::ParseResult::Success) return nullptr;
  show_help = options[0].is_present;
  return options[1].value;
#else
  if (argc == 2 && (Equal(argv[1], "-h") || Equal(argv[1], "--help"))) {
    show_help = true;
    return nullptr;
  }
  if (argc == 3 && (Equal(argv[1], "-i") || Equal(argv[1], "--input"))) {
    return argv[2];
  }
  return nullptr;
#endif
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

  std::FILE* file{std::fopen(input_path, "rb")};
  if (file == nullptr) {
    std::fprintf(stderr, "Cannot open %s\n", input_path);
    return EXIT_FAILURE;
  }
  if (std::fseek(file, 0, SEEK_END) != 0) {
    std::fclose(file);
    return EXIT_FAILURE;
  }
  const long length{std::ftell(file)};
  if (length < 0 || std::fseek(file, 0, SEEK_SET) != 0) {
    std::fclose(file);
    return EXIT_FAILURE;
  }
  char* content{new char[static_cast<prism::Size>(length) + 1]};
  const auto size{std::fread(content, 1, static_cast<prism::Size>(length), file)};
  const int close_result{std::fclose(file)};
  const bool read_failed{size != static_cast<prism::Size>(length) ||
                         close_result != 0};
  if (read_failed) {
    delete[] content;
    return EXIT_FAILURE;
  }
  content[size] = '\0';
  const prism::CompileResult result{
      prism::Compiler{}.Compile({content, size})};
  for (const auto& diagnostic : result.diagnostics) {
    std::fprintf(stderr, "%s:%zu:%zu: %s\n", input_path,
                 diagnostic.span.start.line, diagnostic.span.start.column,
                 diagnostic.message);
  }
  delete[] content;
  return result.Succeeded() ? EXIT_SUCCESS : EXIT_FAILURE;
}
