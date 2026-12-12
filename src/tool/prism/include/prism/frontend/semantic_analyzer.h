// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_SEMANTIC_ANALYZER_H_
#define PRISM_FRONTEND_SEMANTIC_ANALYZER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/ast.h"
#include "prism/frontend/diagnostic.h"
#include "prism/semantic/model.h"

namespace prism {
class SemanticAnalyzer {
 public:
  bool Analyze(const CompilationUnit& unit, SemanticModel& model,
               std::vector<Diagnostic>& diagnostics,
               const std::vector<DeclaredType>& imports = {}) const;
};
}  // namespace prism

#endif  // PRISM_FRONTEND_SEMANTIC_ANALYZER_H_
