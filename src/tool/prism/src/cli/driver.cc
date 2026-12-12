// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "driver.h"
#include "prism/compiler.h"
#include "prism/generator/cpp/cpp_generator.h"

namespace prism {
namespace {
void PrintUsage() {
  std::puts(
      "Usage: prismc -i <file.prism> [--generator cpp --output <header>]");
  std::puts("  --header-path <path>  Logical include path for the guard");
  std::puts("  --bindings <path>  C++ primitive mapping file");
  std::puts("  -h, --help    Show this help");
}

struct Options {
  std::string_view input{};
  std::string_view generator{};
  std::string_view output{};
  std::string_view header_path{};
  std::string_view bindings{};
};

bool ParseOptions(int argc, char** argv, Options& options) {
  for (int i = 1; i < argc; ++i) {
    const std::string_view option{argv[i]};
    std::string_view* target{nullptr};

    if (option == "-i" || option == "--input")
      target = &options.input;
    else if (option == "-g" || option == "--generator")
      target = &options.generator;
    else if (option == "--bindings")
      target = &options.bindings;
    else if (option == "--header-path")
      target = &options.header_path;
    else if (option == "-o" || option == "--output")
      target = &options.output;
    else
      return false;

    if (!target->empty() || ++i == argc) return false;
    *target = argv[i];
    if (target->empty() || target->starts_with('-')) return false;
  }

  return !options.input.empty() &&
         ((options.generator.empty() && options.output.empty() &&
           options.header_path.empty() && options.bindings.empty()) ||
          (options.generator == "cpp" && !options.output.empty()));
}

bool ReadSource(const char* path, std::string& content) {
  std::ifstream file{path, std::ios::binary};
  if (!file) {
    std::fprintf(stderr, "Cannot open %s\n", path);
    return false;
  }

  char buffer[4096];
  while (file.read(buffer, sizeof(buffer))) {
    content.append(buffer, sizeof(buffer));
  }

  content.append(buffer, static_cast<std::size_t>(file.gcount()));
  if (file.bad() || !file.eof()) {
    std::fprintf(stderr, "Cannot read %s\n", path);
    return false;
  }

  return true;
}

void PrintDiagnostics(const char* path, const CompileResult& result) {
  for (const auto& diagnostic : result.diagnostics) {
    std::fprintf(stderr, "%s:%zu:%zu: %s\n", path, diagnostic.span.start.line,
                 diagnostic.span.start.column, diagnostic.message);
  }
}

bool CheckOutputPath(const Options& options) {
  std::error_code path_error;
  const bool same_file{std::filesystem::equivalent(
      options.input.data(), options.output.data(), path_error)};

  if (options.input == options.output || same_file ||
      (!options.bindings.empty() && (options.bindings == options.output ||
       std::filesystem::equivalent(options.bindings.data(), options.output.data(), path_error)))) {
    std::fputs("Input and output must differ\n", stderr);
    return false;
  }

  return true;
}

bool WriteOutput(const char* path, const std::string& content) {
  std::ofstream output{path, std::ios::binary};
  output << content;
  output.close();

  if (!output) {
    std::fputs("Cannot write output file\n", stderr);
    return false;
  }

  return true;
}

bool ReadBindings(const Options& options, CppBindings& bindings) {
  if (options.bindings.empty()) return true;
  std::string content;
  if (!ReadSource(options.bindings.data(), content)) return false;
  std::istringstream input{content};
  std::string line;
  CppBindings parsed;
  while (std::getline(input, line)) {
    std::istringstream row{line};
    std::string key, value, extra;
    if (!(row >> key) || key.starts_with('#')) continue;
    if (!(row >> value) || (row >> extra)) return false;
    if (key == "include") {
      if (value.size() < 3 ||
          !((value.front() == '<' && value.back() == '>') ||
            (value.front() == '"' && value.back() == '"'))) return false;
      parsed.includes.push_back(value);
    } else {
      PrimitiveType type{};
      if (!ResolvePrimitive(key, type) ||
          !parsed.types.emplace(type, value).second) return false;
    }
  }
  if (parsed.types.size() != CppBindings::Standard().types.size()) return false;
  bindings = std::move(parsed);
  return true;
}

bool GenerateOutput(const Options& options, const SemanticModel& model) {
  std::ostringstream generated;
  std::string error;
  const std::string header_path{options.header_path.empty()
      ? std::filesystem::path{options.output}.filename().generic_string()
      : std::string{options.header_path}};
  CppBindings bindings = CppBindings::Standard();
  if (!ReadBindings(options, bindings)) {
    std::fputs("Invalid C++ bindings file\\n", stderr);
    return false;
  }
  if (!CppGenerator{std::move(bindings)}.Generate(model, header_path, generated, error)) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return false;
  }

  return CheckOutputPath(options) &&
         WriteOutput(options.output.data(), generated.str());
}

bool CompileFile(const Options& options) {
  std::string content{};
  if (!ReadSource(options.input.data(), content)) return false;

  const auto result{Compiler{}.Compile(content)};
  PrintDiagnostics(options.input.data(), result);
  if (!result.Succeeded()) return false;

  return options.generator.empty() || GenerateOutput(options, result.model);
}
}  // namespace

int RunCommandLine(int argc, char** argv) {
  if (argc == 2 && (std::string_view{argv[1]} == "-h" ||
                    std::string_view{argv[1]} == "--help")) {
    PrintUsage();
    return EXIT_SUCCESS;
  }

  Options options{};
  if (!ParseOptions(argc, argv, options)) {
    PrintUsage();
    return EXIT_FAILURE;
  }

  return CompileFile(options) ? EXIT_SUCCESS : EXIT_FAILURE;
}
}  // namespace prism
