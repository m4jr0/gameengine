// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_COMPILER_H_
#define COMET_TOOL_ASSETC_COMPILER_H_

namespace comet {
namespace tool {
namespace assetc {
// Paths are borrowed, null-terminated UTF-8 strings. A null metadata path
// keeps metadata beside the source assets.
struct CompilerOptions {
  const char* asset_path{"assets"};
  const char* resource_path{"resources"};
  const char* metadata_path{nullptr};
  bool force{false};
};

// Standalone compiler for tool executables. Compile owns Comet's process-wide
// services until all export jobs finish. Call it from the main thread with
// no engine or other compiler running.
class Compiler {
 public:
  [[nodiscard]] bool Compile(const CompilerOptions& options);

  // Parse the standard assetc options and return a process exit code.
  [[nodiscard]] int Run(int argc, const char* const* argv);
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_COMPILER_H_
