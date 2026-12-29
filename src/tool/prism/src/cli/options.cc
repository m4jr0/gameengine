// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "options.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <charconv>
#include <cstdio>
////////////////////////////////////////////////////////////////////////////////

#include "prism/generator/generator_registry.h"

namespace prism {
namespace {
constexpr std::size_t kMaxBindingFiles{256};

bool IsValidBatch(const GeneratorOptions& generator) {
  // Each manifest row supplies its own input, output and header path.
  return !generator.batch.empty() &&
         generator.output.empty() &&
         generator.header_path.empty();
}

bool IsValidSingleInput(const GeneratorOptions& generator) {
  return generator.batch.empty() && !generator.output.empty();
}

bool ValidateOptions(
    const Options& options, const GeneratorRegistry& registry) {
  // Case: validate one source without generating output.
  if (options.generators.empty()) return !options.input.empty();

  for (const auto& generator : options.generators) {
    if (!registry.Contains(generator.name)) return false;

    const bool valid{
        options.input.empty() ? IsValidBatch(generator)
                              : IsValidSingleInput(generator)};
    if (!valid) return false;
  }

  return true;
}

bool ParseJobs(std::string_view value, std::size_t& jobs) {
  const auto* end{value.data() + value.size()};
  const auto result{std::from_chars(value.data(), end, jobs)};
  return result.ec == std::errc{} && result.ptr == end && jobs != 0;
}

bool SetOnce(std::string_view& target, std::string_view value) {
  if (!target.empty()) return false;
  target = value;
  return true;
}

bool ParseGeneratorOption(
    std::string_view option, std::string_view value,
    std::vector<GeneratorOptions>& generators, std::size_t& binding_count) {
  const bool is_generator{option == "-g" || option == "--generator"};
  // Allow output options before the first -g for existing invocations.
  // Each subsequent -g starts a new group with its own bindings and outputs.
  if (generators.empty() || (is_generator && !generators.back().name.empty())) {
    generators.emplace_back();
  }

  auto& generator{generators.back()};
  if (is_generator) return SetOnce(generator.name, value);
  if (option == "--batch") return SetOnce(generator.batch, value);
  if (option == "--header-path") return SetOnce(generator.header_path, value);
  if (option == "-o" || option == "--output") {
    return SetOnce(generator.output, value);
  }

  if (option == "--bindings") {
    if (++binding_count > kMaxBindingFiles) {
      std::fprintf(
          stderr, "too many binding files (maximum %zu)\n", kMaxBindingFiles);
      return false;
    }

    generator.bindings.push_back(value);
    return true;
  }

  return false;
}
}  // namespace

void PrintUsage() {
  std::puts("Usage: prismc -i <file.prism> [-g <name> -o <file>]...");
  std::puts(
      "       prismc -g <name> --batch <manifest> [-g <name> --batch "
      "<manifest>]...");
  std::puts("  -i, --input <file>  Input source");
  std::puts(
      "  -g, --generator <name>  Start a group (cpp, cpp-handlers, schema)");
  std::puts("  -o, --output <path>  Output file");
  std::puts(
      "  --batch <manifest>  Tab-separated input, output, header path rows");
  std::puts("  --header-path <path>  Logical include path for the guard");
  std::puts("  -I, --import-dir <directory>  Import root (repeatable)");
  std::puts("  -j, --jobs <count>  Module indexing workers (default: 1)");
  std::puts("  --public-headers  Use ordinary headers for generated imports");
  std::puts("  --bindings <path>  Generator binding file (repeatable)");
  std::puts("  -h, --help    Show this help");
}

bool ParseOptions(
    int argc, char** argv, Options& options,
    const GeneratorRegistry& registry) {
  bool jobs_set{false};
  std::size_t binding_count{0};

  for (int i{1}; i < argc; ++i) {
    const std::string_view option{argv[i]};

    if (option == "--public-headers") {
      if (options.public_headers) return false;
      options.public_headers = true;
      continue;
    }

    if (++i == argc) return false;

    const std::string_view value{argv[i]};
    if (value.empty() || value.starts_with('-')) return false;

    if (option == "-j" || option == "--jobs") {
      if (jobs_set || !ParseJobs(value, options.jobs)) return false;
      jobs_set = true;
    } else if (option == "-I" || option == "--import-dir") {
      options.import_roots.emplace_back(value);
    } else if (option == "-i" || option == "--input") {
      if (!SetOnce(options.input, value)) return false;
    } else if (!ParseGeneratorOption(
                   option, value, options.generators, binding_count)) {
      return false;
    }
  }

  return ValidateOptions(options, registry);
}
}  // namespace prism
