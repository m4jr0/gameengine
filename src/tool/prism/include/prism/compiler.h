// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_COMPILER_H_
#define PRISM_COMPILER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
#include <functional>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/diagnostic.h"
#include "prism/semantic/model.h"

namespace prism {
struct CompileResult {
  SemanticModel model{};
  std::vector<Diagnostic> diagnostics{};

  [[nodiscard]] bool Succeeded() const { return diagnostics.empty(); }
};

// Resolve a qualified import to a validated declaration.
using ImportResolver = std::function<bool(
    const std::vector<std::string_view>&, DeclaredType&)>;

class Compiler {
 public:
  [[nodiscard]] CompileResult Compile(std::string_view source,
                                      const ImportResolver& resolver = {}) const;
};
}  // namespace prism

#endif  // PRISM_COMPILER_H_
