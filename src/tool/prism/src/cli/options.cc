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
  // Case: prismc -i example.prism validates the source and its imports.
  // An input is still required even when no output is requested.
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

struct ParseState {
  Options& options;
  std::size_t binding_count{0};
  bool jobs_set{false};

  GeneratorOptions& CurrentGenerator() {
    // Existing commands may specify output options before the first -g.
    auto& generators{options.generators};
    if (generators.empty()) generators.emplace_back();
    return generators.back();
  }
};

bool SetOnce(std::string_view value, std::string_view& target) {
  if (!target.empty()) return false;
  target = value;
  return true;
}

bool ParseInput(std::string_view value, ParseState& state) {
  return SetOnce(value, state.options.input);
}

bool ParseGenerator(std::string_view value, ParseState& state) {
  // Each subsequent -g starts a group with its own bindings and outputs.
  if (!state.CurrentGenerator().name.empty()) {
    state.options.generators.emplace_back();
  }

  state.CurrentGenerator().name = value;
  return true;
}

bool ParseOutput(std::string_view value, ParseState& state) {
  return SetOnce(value, state.CurrentGenerator().output);
}

bool ParseBatch(std::string_view value, ParseState& state) {
  return SetOnce(value, state.CurrentGenerator().batch);
}

bool ParseHeaderPath(std::string_view value, ParseState& state) {
  return SetOnce(value, state.CurrentGenerator().header_path);
}

bool ParseImportDir(std::string_view value, ParseState& state) {
  state.options.import_roots.emplace_back(value);
  return true;
}

bool ParseJobs(std::string_view value, ParseState& state) {
  if (state.jobs_set) return false;

  const auto* end{value.data() + value.size()};
  auto& jobs{state.options.jobs};
  const auto result{std::from_chars(value.data(), end, jobs)};
  if (result.ec != std::errc{} || result.ptr != end || jobs == 0) return false;

  state.jobs_set = true;
  return true;
}

bool ParsePublicHeaders(std::string_view, ParseState& state) {
  if (state.options.public_headers) return false;
  state.options.public_headers = true;
  return true;
}

bool ParseBindings(std::string_view value, ParseState& state) {
  if (++state.binding_count > kMaxBindingFiles) {
    std::fprintf(
        stderr, "too many binding files (maximum %zu)\n", kMaxBindingFiles);
    return false;
  }

  state.CurrentGenerator().bindings.push_back(value);
  return true;
}

bool ParseHelp(std::string_view, ParseState& state) {
  state.options.show_help = true;
  return true;
}

struct OptionSpec {
  const char* short_name;
  const char* name;
  const char* argument;
  const char* description;
  bool (*parse)(std::string_view, ParseState&);
};

constexpr OptionSpec kOptions[]{
    {"-i", "--input", "<file>", "Input source", ParseInput},
    {"-g", "--generator", "<name>", "Start a group (cpp, cpp-handlers, schema)",
     ParseGenerator},
    {"-o", "--output", "<path>", "Output file", ParseOutput},
    {nullptr, "--batch", "<manifest>",
     "Tab-separated input, output, header path rows", ParseBatch},
    {nullptr, "--header-path", "<path>", "Logical include path for the guard",
     ParseHeaderPath},
    {"-I", "--import-dir", "<directory>", "Import root (repeatable)",
     ParseImportDir},
    {"-j", "--jobs", "<count>", "Module indexing workers (default: 1)",
     ParseJobs},
    {nullptr, "--public-headers", nullptr,
     "Use ordinary headers for generated imports", ParsePublicHeaders},
    {nullptr, "--bindings", "<path>", "Generator binding file (repeatable)",
     ParseBindings},
    {"-h", "--help", nullptr, "Show this help", ParseHelp},
};

constexpr const OptionSpec* FindOption(std::string_view name) {
  for (const auto& option : kOptions) {
    if (name == option.name ||
        (option.short_name && name == option.short_name)) {
      return &option;
    }
  }

  return nullptr;
}
}  // namespace

void PrintUsage() {
  std::puts("Usage: prismc -i <file.prism> [-g <name> -o <file>]...");
  std::puts(
      "       prismc -g <name> --batch <manifest> [-g <name> --batch "
      "<manifest>]...");

  for (const auto& option : kOptions) {
    std::fputs("  ", stdout);
    if (option.short_name) std::printf("%s, ", option.short_name);
    std::fputs(option.name, stdout);
    if (option.argument) std::printf(" %s", option.argument);
    std::printf("  %s\n", option.description);
  }
}

bool ParseOptions(
    int argc, char** argv, const GeneratorRegistry& registry,
    Options& options) {
  ParseState state{options};
  for (int i{1}; i < argc; ++i) {
    const auto* option{FindOption(argv[i])};
    if (!option) return false;

    std::string_view value{};
    if (option->argument) {
      if (++i == argc) return false;
      value = argv[i];
      if (value.empty() || value.starts_with('-')) return false;
    }

    if (!option->parse(value, state)) return false;
    if (options.show_help) return argc == 2;
  }

  return ValidateOptions(options, registry);
}
}  // namespace prism
