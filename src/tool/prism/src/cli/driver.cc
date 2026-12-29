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
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "file_io.h"
#include "module_resolver.h"
#include "options.h"
#include "prism/compiler.h"
#include "prism/generator/generator_registry.h"

namespace prism {
namespace {
// All generators share this budget, including repeated binding files.
constexpr std::size_t kMaxBindingBytes{16 * 1024 * 1024};

struct Request {
  std::filesystem::path input{};
  std::string output{};
  std::string header{};
  const CompileResult* result{nullptr};  // Owned by the module resolver.
};

struct GenerationJob {
  std::unique_ptr<Generator> generator{};
  std::vector<Request> requests{};
};

bool LoadBindings(
    const GeneratorOptions& options, std::size_t& remaining,
    std::vector<std::string>& bindings) {
  bindings.reserve(options.bindings.size());

  for (const auto path : options.bindings) {
    auto& content{bindings.emplace_back()};
    if (!ReadSource(path.data(), content, remaining) || content.empty()) {
      std::fprintf(stderr, "cannot read bindings: %s\n", path.data());
      return false;
    }

    remaining -= content.size();
  }

  return true;
}

std::unique_ptr<Generator> CreateGenerator(
    const GeneratorOptions& options, const GeneratorRegistry& registry,
    std::size_t& remaining) {
  std::vector<std::string> bindings{};
  if (!LoadBindings(options, remaining, bindings)) return nullptr;

  std::string error{};
  auto generator{registry.Create(options.name, bindings, error)};
  if (!generator) {
    for (std::size_t i{0}; i < options.bindings.size(); ++i) {
      std::fprintf(
          stderr, "binding file %zu: %s\n", i + 1, options.bindings[i].data());
    }

    std::fprintf(stderr, "%s\n", error.c_str());
  }

  return generator;
}

bool LoadRequests(
    std::string_view input, const GeneratorOptions& options,
    std::vector<Request>& requests) {
  // Case: a single input shared by all generators.
  if (options.batch.empty()) {
    requests.push_back({
        .input = std::filesystem::path{input},
        .output = std::string{options.output},
        .header = std::string{options.header_path},
    });

    return true;
  }

  // Case: the generator has its own batch manifest.
  std::string content{};
  if (!ReadSource(options.batch.data(), content)) return false;

  std::istringstream stream{std::move(content)};
  std::string line{};
  while (std::getline(stream, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();

    // Each row has exactly three tab-separated fields.
    const auto first_tab{line.find('\t')};
    if (first_tab == std::string::npos) return false;

    const auto output_start{first_tab + 1};
    const auto second_tab{line.find('\t', output_start)};
    if (second_tab == std::string::npos) return false;

    const auto header_start{second_tab + 1};
    if (line.find('\t', header_start) != std::string::npos) return false;

    if (first_tab == 0 ||               // Empty input path.
        second_tab == output_start ||   // Empty output path.
        header_start == line.size()) {  // Empty header path.
      return false;
    }

    // File APIs would truncate a path containing an embedded null.
    if (line.find('\0') != std::string::npos) return false;

    requests.push_back({
        .input = line.substr(0, first_tab),
        .output = line.substr(output_start, second_tab - output_start),
        .header = line.substr(header_start),
    });
  }

  return stream.eof() && !requests.empty();
}

bool PrepareJobs(
    const Options& options, const GeneratorRegistry& registry,
    std::vector<GenerationJob>& jobs) {
  std::size_t remaining{kMaxBindingBytes};
  jobs.reserve(options.generators.size());

  for (const auto& group : options.generators) {
    auto& job{jobs.emplace_back()};
    if (!LoadRequests(options.input, group, job.requests)) {
      std::fprintf(stderr, "invalid batch manifest: %s\n", group.batch.data());
      return false;
    }

    job.generator = CreateGenerator(group, registry, remaining);
    if (!job.generator) return false;
  }

  return true;
}

const CompileResult* CompileInput(
    const std::filesystem::path& input, ModuleResolver& resolver) {
  std::error_code error{};
  const auto path{std::filesystem::canonical(input, error)};
  if (error) {
    std::fputs("invalid input path\n", stderr);
    return nullptr;
  }

  const auto* result{resolver.Compile(path)};
  if (!result) return nullptr;

  PrintDiagnostics(path.string().c_str(), *result);
  return result->Succeeded() ? result : nullptr;
}

bool CompileRequests(
    std::vector<GenerationJob>& jobs, ModuleResolver& resolver) {
  // The resolver caches each module by canonical path across all generators.
  for (auto& job : jobs) {
    for (auto& request : job.requests) {
      request.result = CompileInput(request.input, resolver);
      if (!request.result) return false;
    }
  }

  return true;
}

bool IsGeneratorInput(
    const Options& options, const std::filesystem::path& output) {
  for (const auto& group : options.generators) {
    if (!group.batch.empty() && IsSameFile(group.batch, output)) return true;

    for (const auto binding : group.bindings) {
      if (IsSameFile(binding, output)) return true;
    }
  }

  return false;
}

bool ValidateOutputs(
    const Options& options, const ModuleResolver& resolver,
    const std::vector<GenerationJob>& jobs) {
  std::set<std::filesystem::path> outputs{};
  for (const auto& job : jobs) {
    for (const auto& request : job.requests) {
      std::error_code error{};
      const auto path{std::filesystem::absolute(request.output, error)};
      if (error) return false;

      const auto output{std::filesystem::weakly_canonical(path, error)};
      if (error || !outputs.insert(output).second) return false;

      // All input modules are now registered, including those outside -I roots.
      if (!resolver.ValidateOutputPath(output)) return false;
      if (IsGeneratorInput(options, output)) return false;
      if (!ValidateOutputOwnership(*job.generator, request.output)) {
        return false;
      }
    }
  }

  return true;
}

bool GenerateOutput(const Request& request, const Generator& generator) {
  std::ostringstream generated{};
  std::string error{};
  const auto header{
      request.header.empty()
          ? std::filesystem::path{request.output}.filename().generic_string()
          : request.header};

  if (!generator.Generate(request.result->model, header, generated, error)) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return false;
  }

  std::string previous{};
  if (!ValidateOutputOwnership(generator, request.output, &previous)) {
    return false;
  }

  const auto content{std::move(generated).str()};
  if (previous == content) return true;
  return WriteOutput(request.output.c_str(), content);
}

bool GenerateOutputs(const std::vector<GenerationJob>& jobs) {
  for (const auto& job : jobs) {
    for (const auto& request : job.requests) {
      if (!GenerateOutput(request, *job.generator)) return false;
    }
  }

  return true;
}

bool CompileFile(const Options& options, const GeneratorRegistry& registry) {
  ModuleResolver resolver{};
  if (!resolver.Index(
          options.import_roots, options.jobs, options.public_headers)) {
    std::fputs("invalid import roots\n", stderr);
    return false;
  }

  if (options.generators.empty()) {
    return CompileInput(options.input, resolver) != nullptr;
  }

  // Validate all modules and destinations before writing the first output.
  std::vector<GenerationJob> jobs{};
  if (!PrepareJobs(options, registry, jobs)) return false;
  if (!CompileRequests(jobs, resolver)) return false;
  if (!ValidateOutputs(options, resolver, jobs)) {
    std::fputs("invalid output path\n", stderr);
    return false;
  }

  return GenerateOutputs(jobs);
}
}  // namespace

int RunCommandLine(int argc, char** argv) {
  const auto registry{GeneratorRegistry::Builtins()};
  Options options{};
  if (!ParseOptions(argc, argv, registry, options)) {
    PrintUsage();
    return EXIT_FAILURE;
  }

  if (options.show_help) {
    PrintUsage();
    return EXIT_SUCCESS;
  }

  return CompileFile(options, registry) ? EXIT_SUCCESS : EXIT_FAILURE;
}
}  // namespace prism
