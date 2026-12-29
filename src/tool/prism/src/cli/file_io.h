// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_CLI_FILE_IO_H_
#define PRISM_CLI_FILE_IO_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstddef>
#include <filesystem>
#include <limits>
#include <string>
////////////////////////////////////////////////////////////////////////////////

#include "prism/compiler.h"

namespace prism {
class Generator;

bool ReadSource(
    const char* path, std::string& content,
    std::size_t max_bytes = std::numeric_limits<std::size_t>::max());
[[nodiscard]] bool ValidateOutputOwnership(
    const Generator& generator, const std::string& output,
    std::string* existing = nullptr);
void PrintDiagnostics(const char* path, const CompileResult& result);
bool WriteOutput(const char* path, const std::string& content);
bool IsSameFile(const std::filesystem::path& a, const std::filesystem::path& b);
}  // namespace prism

#endif  // PRISM_CLI_FILE_IO_H_
