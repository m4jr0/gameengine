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

struct OptionDescr {
  const char* short_name;
  const char* name;
  const char* argument;
  const char* description;
  bool (*parse)(std::string_view, ParseState&);
};

constexpr OptionDescr kOptions[]{
    {
        .short_name = "-i",
        .name = "--input",
        .argument = "<file>",
        .description = "Input source",
        .parse = ParseInput,
    },
    {
        .short_name = "-g",
        .name = "--generator",
        .argument = "<name>",
        .description = "Start a group",
        .parse = ParseGenerator,
    },
    {
        .short_name = "-o",
        .name = "--output",
        .argument = "<path>",
        .description = "Output file",
        .parse = ParseOutput,
    },
    {
        .short_name = nullptr,
        .name = "--batch",
        .argument = "<manifest>",
        .description = "Tab-separated input, output, header path rows",
        .parse = ParseBatch,
    },
    {
        .short_name = nullptr,
        .name = "--header-path",
        .argument = "<path>",
        .description = "Logical include path for the guard",
        .parse = ParseHeaderPath,
    },
    {
        .short_name = "-I",
        .name = "--import-dir",
        .argument = "<directory>",
        .description = "Import root (repeatable)",
        .parse = ParseImportDir,
    },
    {
        .short_name = "-j",
        .name = "--jobs",
        .argument = "<count>",
        .description = "Module indexing workers (default: 1)",
        .parse = ParseJobs,
    },
    {
        .short_name = nullptr,
        .name = "--public-headers",
        .argument = nullptr,
        .description = "Use ordinary headers for generated imports",
        .parse = ParsePublicHeaders,
    },
    {
        .short_name = nullptr,
        .name = "--bindings",
        .argument = "<path>",
        .description = "Generator binding file (repeatable)",
        .parse = ParseBindings,
    },
    {
        .short_name = "-h",
        .name = "--help",
        .argument = nullptr,
        .description = "Show this help",
        .parse = ParseHelp,
    },
};

constexpr const OptionDescr* FindOption(std::string_view name) {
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
    std::printf("  %s", option.description);
    if (option.parse == ParseGenerator) {
      std::printf(
          " (%s, %s, %s)", generator_name::kCpp, generator_name::kCppHandlers,
          generator_name::kSchema);
    }

    std::putchar('\n');
  }
}

bool ParseOptions(
    int argc, char** argv, const GeneratorRegistry& registry,
    Options& options) {
  ParseState state{options};
  for (int i{1}; i < argc; ++i) {
    const auto* descr{FindOption(argv[i])};
    if (!descr) return false;

    std::string_view value{};
    if (descr->argument) {
      if (++i == argc) return false;

      value = argv[i];
      if (value.empty() || value.starts_with('-')) return false;
    }

    if (!descr->parse(value, state)) return false;
    if (options.show_help) return argc == 2;
  }

  return ValidateOptions(options, registry);
}
}  // namespace prism
