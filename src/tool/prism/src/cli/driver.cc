// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "driver.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "file_io.h"
#include "module_resolver.h"
#include "prism/compiler.h"
#include "prism/generator/generator_registry.h"

namespace prism {
namespace {
void PrintUsage() {
  std::puts(
      "Usage: prismc -i <file.prism> [--generator <name> --output <file>]");
  std::puts(
      "  --batch <manifest>  Tab-separated input, output, header path rows");
  std::puts("  -i, --input <file>  Input source");
  std::puts(
      "  -g, --generator <name>  Output generator (cpp, cpp-handlers, schema)");
  std::puts("  -o, --output <path>  Output file");
  std::puts("  --header-path <path>  Logical include path for the guard");
  std::puts("  -I, --import-dir <directory>  Import root (repeatable)");
  std::puts("  -j, --jobs <count>  Module indexing workers (default: 1)");
  std::puts("  --public-headers  Use ordinary headers for generated imports");
  std::puts("  --bindings <path>  Generator binding file (repeatable)");
  std::puts("  -h, --help    Show this help");
}

struct Options {
  std::size_t jobs{1};
  std::string_view batch{};
  std::string_view input{};
  std::string_view generator{};
  std::string_view output{};
  std::string_view header_path{};
  std::vector<std::string_view> bindings{};
  std::vector<std::filesystem::path> import_roots{};
  bool public_headers{false};
};

bool ParseOptions(
    int argc, char** argv, Options& options,
    const GeneratorRegistry& registry) {
  bool jobs_set{false};

  for (int i = 1; i < argc; ++i) {
    const std::string_view option{argv[i]};

    if (option == "--public-headers") {
      if (options.public_headers) return false;
      options.public_headers = true;
      continue;
    }

    if (option == "-j" || option == "--jobs") {
      if (jobs_set || ++i == argc) return false;

      const std::string_view value{argv[i]};
      const auto result{std::from_chars(
          value.data(), value.data() + value.size(), options.jobs)};

      if (result.ec != std::errc{} ||
          result.ptr != value.data() + value.size() ||
          options.jobs == 0) {
        return false;
      }

      jobs_set = true;
      continue;
    }

    if (option == "-I" || option == "--import-dir") {
      if (++i == argc || !*argv[i] || argv[i][0] == '-') return false;
      options.import_roots.emplace_back(argv[i]);
      continue;
    }

    if (option == "--bindings") {
      if (++i == argc || !*argv[i] || argv[i][0] == '-') return false;
      options.bindings.emplace_back(argv[i]);
      continue;
    }

    std::string_view* target{nullptr};

    if (option == "--batch") {
      target = &options.batch;
    } else if (option == "-i" || option == "--input") {
      target = &options.input;
    } else if (option == "-g" || option == "--generator")
      target = &options.generator;
    else if (option == "--header-path")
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

  if (!options.batch.empty()) {
    return options.input.empty() &&
           options.output.empty() &&
           options.header_path.empty() &&
           registry.Contains(options.generator);
  }

  return !options.input.empty() &&
         ((options.generator.empty() &&
           options.output.empty() &&
           options.header_path.empty() &&
           options.bindings.empty()) ||
          (registry.Contains(options.generator) && !options.output.empty()));
}

bool ValidateOutputOwnership(
    const Generator& generator, std::string_view output,
    std::string* existing = nullptr) {
  std::error_code status_error{};
  const auto status{std::filesystem::symlink_status(output, status_error)};
  if (status.type() == std::filesystem::file_type::not_found &&
      (!status_error || status_error == std::errc::no_such_file_or_directory)) {
    return true;
  }

  std::string previous{};
  if (status_error ||
      !std::filesystem::is_regular_file(status) ||
      std::filesystem::hard_link_count(output, status_error) != 1 ||
      status_error ||
      !ReadSource(output.data(), previous) ||
      !generator.OwnsOutput(previous)) {
    std::fputs("refusing to overwrite non-generated output\n", stderr);
    return false;
  }

  if (existing) *existing = std::move(previous);
  return true;
}

std::unique_ptr<Generator> CreateGenerator(
    const Options& options, const GeneratorRegistry& registry) {
  std::string error{};
  std::vector<std::string> bindings{};
  bindings.reserve(options.bindings.size());

  for (const auto path : options.bindings) {
    std::string content{};
    if (!ReadSource(path.data(), content) || content.empty()) {
      std::fprintf(stderr, "cannot read bindings: %s\n", path.data());
      return nullptr;
    }

    bindings.push_back(std::move(content));
  }

  auto generator{registry.Create(options.generator, bindings, error)};
  if (!generator) {
    for (std::size_t i{0}; i < options.bindings.size(); ++i) {
      std::fprintf(
          stderr, "binding file %zu: %s\n", i + 1, options.bindings[i].data());
    }

    std::fprintf(stderr, "%s\n", error.c_str());
    return nullptr;
  }

  return generator;
}

bool GenerateOutput(
    const Options& options, const SemanticModel& model, Generator& generator) {
  std::ostringstream generated{};
  std::string error{};
  const std::string header_path{
      options.header_path.empty()
          ? std::filesystem::path{options.output}.filename().generic_string()
          : std::string{options.header_path}};

  if (!generator.Generate(model, header_path, generated, error)) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return false;
  }

  std::string previous{};
  if (!ValidateOutputOwnership(generator, options.output, &previous))
    return false;

  const auto content{generated.str()};
  if (previous == content) return true;
  return WriteOutput(options.output.data(), content);
}

struct Request {
  std::filesystem::path input{};
  std::string output{};
  std::string header{};
};

bool LoadRequests(const Options& options, std::vector<Request>& requests) {
  if (options.batch.empty()) {
    requests.push_back({
        .input = std::filesystem::path{options.input},
        .output = std::string{options.output},
        .header = std::string{options.header_path},
    });
  } else {
    std::string content{};
    if (!ReadSource(options.batch.data(), content)) return false;

    std::istringstream stream{content};
    std::string line{};

    while (std::getline(stream, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();

      const auto first{line.find('\t')};
      if (first == std::string::npos) return false;

      const auto second{line.find('\t', first + 1)};
      if (second == std::string::npos ||
          line.find('\t', second + 1) != std::string::npos) {
        return false;
      }

      if (first == 0 ||
          second == first + 1 ||
          second + 1 == line.size() ||
          line.find('\0') != std::string::npos) {
        return false;
      }

      requests.push_back({
          .input = line.substr(0, first),
          .output = line.substr(first + 1, second - first - 1),
          .header = line.substr(second + 1),
      });
    }
  }

  return !requests.empty();
}

bool CompileFile(const Options& options, const GeneratorRegistry& registry) {
  std::vector<Request> requests{};
  if (!LoadRequests(options, requests)) {
    std::fputs("invalid batch manifest\n", stderr);
    return false;
  }

  ModuleResolver resolver{};
  if (!resolver.Index(
          options.import_roots, options.jobs, options.public_headers)) {
    std::fputs("invalid import roots\n", stderr);
    return false;
  }

  std::unique_ptr<Generator> generator{};
  if (!options.generator.empty()) {
    generator = CreateGenerator(options, registry);
    if (!generator) return false;
  }

  std::set<std::filesystem::path> outputs{};
  for (auto& request : requests) {
    std::error_code error{};
    request.input = std::filesystem::canonical(request.input, error);
    if (error) {
      std::fputs("invalid input path\n", stderr);
      return false;
    }

    if (request.output.empty()) continue;
    const auto output{std::filesystem::weakly_canonical(request.output, error)};
    if (error ||
        !outputs.insert(output).second ||
        !resolver.ValidateOutputPath(request.output) ||
        !ValidateOutputOwnership(*generator, request.output)) {
      std::fputs("invalid output path\n", stderr);
      return false;
    }

    if (!options.batch.empty() && IsSameFile(options.batch, request.output)) {
      return false;
    }

    for (const auto& other : requests) {
      if (IsSameFile(other.input, request.output)) return false;
    }

    for (const auto binding : options.bindings) {
      if (IsSameFile(binding, request.output)) return false;
    }
  }

  // Validate all requested modules before writing any output.
  std::vector<const CompileResult*> results{};
  results.reserve(requests.size());

  for (const auto& request : requests) {
    const auto* result{resolver.Compile(request.input)};
    if (!result) return false;

    PrintDiagnostics(request.input.string().c_str(), *result);
    if (!result->Succeeded()) return false;

    results.push_back(result);
  }

  if (!generator) return true;

  for (std::size_t i{0}; i < requests.size(); ++i) {
    auto output_options{options};
    output_options.output = requests[i].output;
    output_options.header_path = requests[i].header;

    if (!GenerateOutput(output_options, results[i]->model, *generator)) {
      return false;
    }
  }

  return true;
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
