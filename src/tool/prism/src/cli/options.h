// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_CLI_OPTIONS_H_
#define PRISM_CLI_OPTIONS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstddef>
#include <filesystem>
#include <string_view>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
class GeneratorRegistry;

struct GeneratorOptions {
  std::string_view name{};
  std::string_view batch{};
  std::string_view output{};
  std::string_view header_path{};
  std::vector<std::string_view> bindings{};
};

struct Options {
  std::size_t jobs{1};
  std::string_view input{};
  std::vector<std::filesystem::path> import_roots{};
  std::vector<GeneratorOptions> generators{};
  bool public_headers{false};
  bool show_help{false};
};

void PrintUsage();
[[nodiscard]] bool ParseOptions(
    int argc, char** argv, const GeneratorRegistry& registry, Options& options);
}  // namespace prism

#endif  // PRISM_CLI_OPTIONS_H_
