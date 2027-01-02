// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/tool/assetc/compiler.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/command_line/command_line.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
enum class ArgumentResult { Success, Help, Invalid };

enum OptionIndex : usize {
  kHelpOptionIndex,
  kForceOptionIndex,
  kAssetsOptionIndex,
  kResourcesOptionIndex,
  kMetadataOptionIndex,
};

void PrintUsage(const char* executable, const CompilerOptions& defaults) {
  const std::string_view path{executable ? executable : ""};
  const auto separator{path.find_last_of("/\\")};
  const auto* name{
      separator == std::string_view::npos ? executable
                                          : executable + separator + 1};
  std::printf(
      "Usage: %s [-a PATH] [-r PATH] [-m PATH] [-f] [-h]\n",
      name && *name ? name : "assetc");
  std::puts("  -f, --force       Reprocess assets even when unchanged");
  std::puts("  -h, --help        Show this help");
  std::printf(
      "  -a, --assets      Asset input directory (default: %s)\n",
      defaults.asset_path ? defaults.asset_path : "unset");
  std::printf(
      "  -r, --resources   Compiled resource directory (default: %s)\n",
      defaults.resource_path ? defaults.resource_path : "unset");
  std::printf(
      "  -m, --metadata    Generated metadata (default: %s)\n",
      defaults.metadata_path ? defaults.metadata_path : "beside assets");
}

ArgumentResult ParseArguments(
    int argc, const char* const* argv, CompilerOptions& arguments) {
  command_line::Option options[]{
      {
          .name = "help",
          .takes_value = false,
          .is_present = false,
          .value = nullptr,
          .short_name = 'h',
      },
      {
          .name = "force",
          .takes_value = false,
          .is_present = false,
          .value = nullptr,
          .short_name = 'f',
      },
      {
          .name = "assets",
          .takes_value = true,
          .is_present = false,
          .value = nullptr,
          .short_name = 'a',
      },
      {
          .name = "resources",
          .takes_value = true,
          .is_present = false,
          .value = nullptr,
          .short_name = 'r',
      },
      {
          .name = "metadata",
          .takes_value = true,
          .is_present = false,
          .value = nullptr,
          .short_name = 'm',
      },
  };

  const schar* invalid_argument{nullptr};
  const auto result{command_line::Parse(
      argc, argv, options, std::size(options), &invalid_argument)};

  if (result != command_line::ParseResult::Success) {
    std::fprintf(
        stderr, "Invalid argument: %s\n",
        invalid_argument != nullptr ? invalid_argument : "(null)");
    return ArgumentResult::Invalid;
  }

  if (options[kHelpOptionIndex].is_present) {
    return ArgumentResult::Help;
  }

  if (options[kAssetsOptionIndex].is_present) {
    arguments.asset_path = options[kAssetsOptionIndex].value;
  }

  if (options[kResourcesOptionIndex].is_present) {
    arguments.resource_path = options[kResourcesOptionIndex].value;
  }

  if (options[kMetadataOptionIndex].is_present) {
    arguments.metadata_path = options[kMetadataOptionIndex].value;
  }

  if (options[kForceOptionIndex].is_present) arguments.force = true;
  return ArgumentResult::Success;
}
}  // namespace

int Compiler::Run(int argc, const char* const* argv, CompilerOptions defaults) {
  auto options{defaults};
  const auto result{ParseArguments(argc, argv, options)};
  if (result == ArgumentResult::Help) {
    PrintUsage(argc > 0 && argv ? argv[0] : nullptr, defaults);
    return EXIT_SUCCESS;
  }

  if (result == ArgumentResult::Invalid) return EXIT_FAILURE;
  return Compile(options) ? EXIT_SUCCESS : EXIT_FAILURE;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
