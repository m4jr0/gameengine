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
////////////////////////////////////////////////////////////////////////////////

namespace prism {
bool ReadSource(const char* path, std::string& content) {
  std::ifstream file{path, std::ios::binary};
  if (!file) {
    std::fprintf(stderr, "cannot open %s\n", path);
    return false;
  }

  constexpr std::size_t kReadBufferSize{4096};
  char buffer[kReadBufferSize];
  while (file.read(buffer, sizeof(buffer))) {
    content.append(buffer, sizeof(buffer));
  }

  content.append(buffer, static_cast<std::size_t>(file.gcount()));
  if (file.bad() || !file.eof()) {
    std::fprintf(stderr, "cannot read %s\n", path);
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

bool IsSameFile(const std::filesystem::path& a,
                const std::filesystem::path& b) {
  std::error_code error{};
  return a == b || std::filesystem::equivalent(a, b, error);
}
}  // namespace prism
