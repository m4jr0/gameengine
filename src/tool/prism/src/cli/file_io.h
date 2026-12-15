// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_CLI_FILE_IO_H_
#define PRISM_CLI_FILE_IO_H_

// External. ///////////////////////////////////////////////////////////////////
#include <filesystem>
#include <string>
////////////////////////////////////////////////////////////////////////////////

#include "prism/compiler.h"

namespace prism {
bool ReadSource(const char* path, std::string& content);
void PrintDiagnostics(const char* path, const CompileResult& result);
bool WriteOutput(const char* path, const std::string& content);
bool IsSameFile(const std::filesystem::path& a, const std::filesystem::path& b);
}  // namespace prism

#endif  // PRISM_CLI_FILE_IO_H_
