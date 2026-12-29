// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "file_io.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cstdio>
#include <fstream>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "prism/generator/generator.h"

namespace prism {
namespace {
bool IsSingleLinkRegularFile(
    const std::string& path, std::filesystem::file_status status) {
  if (!std::filesystem::is_regular_file(status)) return false;

  std::error_code error{};
  const auto links{std::filesystem::hard_link_count(path, error)};
  return !error && links == 1;
}
}  // namespace

bool ReadSource(const char* path, std::string& content, std::size_t max_bytes) {
  std::ifstream file{path, std::ios::binary};
  if (!file) {
    std::fprintf(stderr, "cannot open %s\n", path);
    return false;
  }

  constexpr std::size_t kReadBufferSize{4096};
  char buffer[kReadBufferSize];
  while (file) {
    file.read(buffer, sizeof(buffer));
    const auto count{static_cast<std::size_t>(file.gcount())};
    if (count > max_bytes) {
      std::fprintf(stderr, "file exceeds remaining byte limit: %s\n", path);
      return false;
    }

    content.append(buffer, count);
    max_bytes -= count;
  }

  if (file.bad() || !file.eof()) {
    std::fprintf(stderr, "cannot read %s\n", path);
    return false;
  }

  return true;
}

bool ValidateOutputOwnership(
    const Generator& generator, const std::string& output,
    std::string* existing) {
  std::error_code error{};
  const auto status{std::filesystem::symlink_status(output, error)};

  // Case: a new destination has no previous owner.
  if (status.type() == std::filesystem::file_type::not_found &&
      (!error || error == std::errc::no_such_file_or_directory)) {
    return true;
  }

  // Reject symbolic and hard links before reading the generation marker.
  // Only overwrite files whose marker this generator recognizes. Preserve
  // handwritten files and outputs from other formats.
  std::string previous{};
  if (error ||
      !IsSingleLinkRegularFile(output, status) ||
      !ReadSource(output.c_str(), previous) ||
      !generator.OwnsOutput(previous)) {
    std::fputs("refusing to overwrite non-generated output\n", stderr);
    return false;
  }

  if (existing) *existing = std::move(previous);
  return true;
}

void PrintDiagnostics(const char* path, const CompileResult& result) {
  for (const auto& diagnostic : result.diagnostics) {
    std::fprintf(
        stderr, "%s:%zu:%zu: %s\n", path, diagnostic.span.start.line,
        diagnostic.span.start.column, diagnostic.message);
  }
}

bool WriteOutput(const char* path, const std::string& content) {
  std::ofstream output{path, std::ios::binary};
  output << content;
  output.close();

  if (!output) {
    std::fputs("cannot write output file\n", stderr);
    return false;
  }

  return true;
}

bool IsSameFile(
    const std::filesystem::path& a, const std::filesystem::path& b) {
  std::error_code error{};
  return a == b || std::filesystem::equivalent(a, b, error);
}
}  // namespace prism
