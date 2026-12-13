// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "driver.h"
#include "file_io.h"
#include "experiment_profile.h"
#include "module_resolver.h"
#include "prism/compiler.h"
#include "prism/generator/generator_registry.h"

namespace prism {
namespace {
void PrintUsage() {
  std::puts(
      "Usage: prismc -i <file.prism> [--generator <name> --output <header>]");
  std::puts("  -i, --input <file>  Input source");
  std::puts("  -g, --generator <name>  Output generator");
  std::puts("  -o, --output <path>  Output file");
  std::puts("  --header-path <path>  Logical include path for the guard");
  std::puts("  -I, --import-dir <directory>  Import root (repeatable)");
  std::puts("  -j, --jobs <count>  Module indexing workers (default: 1)");
  std::puts("  --bindings <path>  Generator binding file");
  std::puts("  -h, --help    Show this help");
}

struct Options {
  std::size_t jobs{1};
  std::string_view input{};
  std::string_view generator{};
  std::string_view output{};
  std::string_view header_path{};
  std::string_view bindings{};
  std::vector<std::filesystem::path> import_roots{};
};

bool ParseOptions(int argc, char** argv, Options& options,
                  const GeneratorRegistry& registry) {
  bool jobs_set{false};
  for (int i = 1; i < argc; ++i) {
    const std::string_view option{argv[i]};

    if (option == "-j" || option == "--jobs") {
      if (jobs_set || ++i == argc) return false;
      const std::string_view value{argv[i]};
      const auto result{std::from_chars(value.data(), value.data() + value.size(),
                                        options.jobs)};
      if (result.ec != std::errc{} || result.ptr != value.data() + value.size() ||
          options.jobs == 0) return false;
      jobs_set = true;
      continue;
    }

    if (option == "-I" || option == "--import-dir") {
      if (++i == argc || !*argv[i] || argv[i][0] == '-') return false;
      options.import_roots.emplace_back(argv[i]);
      continue;
    }

    std::string_view* target{nullptr};

    if (option == "-i" || option == "--input") {
      target = &options.input;
    } else if (option == "-g" || option == "--generator")
      target = &options.generator;
    else if (option == "--bindings") {
      target = &options.bindings;
    } else if (option == "--header-path")
      target = &options.header_path;
    else if (option == "-o" || option == "--output") {
      target = &options.output;
    } else {
      return false;
    }

    if (!target->empty() || ++i == argc) return false;
    *target = argv[i];
    if (target->empty() || target->starts_with('-')) return false;
  }

  return !options.input.empty() &&
         ((options.generator.empty() && options.output.empty() &&
           options.header_path.empty() && options.bindings.empty()) ||
          (registry.Contains(options.generator) && !options.output.empty()));
}

bool GenerateOutput(const Options& options, const SemanticModel& model,
                    const GeneratorRegistry& registry) {
  std::ostringstream generated;
  std::string error;

  const std::string header_path{
      options.header_path.empty()
          ? std::filesystem::path{options.output}.filename().generic_string()
          : std::string{options.header_path}};

  std::string bindings{};
  if (!options.bindings.empty() &&
      (!ReadSource(options.bindings.data(), bindings) || bindings.empty())) {
    std::fputs("cannot read bindings\n", stderr);
    return false;
  }

  auto generator{registry.Create(options.generator, bindings, error)};
  if (!generator ||
      !generator->Generate(model, header_path, generated, error)) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return false;
  }

  return WriteOutput(options.output.data(), generated.str());
}

bool ValidateFilePaths(const Options& options) {
  if (options.output.empty()) return true;
  if (IsSameFile(options.input, options.output)) return false;
  return options.bindings.empty() ||
         !IsSameFile(options.bindings, options.output);
}

bool CompileFile(const Options& options, const GeneratorRegistry& registry) {
  std::string content{};
  if (!ReadSource(options.input.data(), content)) return false;

  ModuleResolver resolver{};
  if (!resolver.Index(options.import_roots, options.jobs)) {
    std::fputs("invalid import roots\n", stderr);
    return false;
  }

  auto profile_start{ProfileClock::now()};
  if (!resolver.ValidateOutputPath(options.output) ||
      !ValidateFilePaths(options)) {
    std::fputs("invalid output path\n", stderr);
    return false;
  }

  std::error_code error;
  const auto path = std::filesystem::canonical(options.input.data(), error);
  if (error) {
    std::fputs("invalid input path\n", stderr);
    return false;
  }

  PrintProfile("path_validation", profile_start);
  profile_start = ProfileClock::now();
  const auto result{resolver.Compile(path, content)};
  PrintProfile("compile", profile_start);
  PrintDiagnostics(options.input.data(), result);
  if (!result.Succeeded()) return false;

  profile_start = ProfileClock::now();
  const auto succeeded{options.generator.empty() ||
                       GenerateOutput(options, result.model, registry)};
  PrintProfile("generation", profile_start);
  return succeeded;
}
}  // namespace

int RunCommandLine(int argc, char** argv) {
  if (argc == 2 && (std::string_view{argv[1]} == "-h" ||
                    std::string_view{argv[1]} == "--help")) {
    PrintUsage();
    return EXIT_SUCCESS;
  }

  const auto registry{GeneratorRegistry::Builtins()};
  Options options{};
  if (!ParseOptions(argc, argv, options, registry)) {
    PrintUsage();
    return EXIT_FAILURE;
  }

  return CompileFile(options, registry) ? EXIT_SUCCESS : EXIT_FAILURE;
}
}  // namespace prism
