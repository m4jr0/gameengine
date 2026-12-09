// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_COMPILER_H_
#define PRISM_COMPILER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/diagnostic.h"
#include "prism/frontend/semantic_analyzer.h"

namespace prism {
struct CompileResult {
  SemanticModel model;
  std::vector<Diagnostic> diagnostics;

  [[nodiscard]] bool Succeeded() const { return diagnostics.empty(); }
};

class Compiler {
 public:
  [[nodiscard]] CompileResult Compile(std::string_view source) const;
};
}  // namespace prism

#endif  // PRISM_COMPILER_H_
