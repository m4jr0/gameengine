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

namespace prism {
enum class PrimitiveType {
  kBool, kS8, kS16, kS32, kS64, kU8, kU16, kU32, kU64, kF32, kF64
};

struct Property {
  std::string name;
  PrimitiveType type{};
};

struct Structure {
  std::string name;
  std::vector<Property> properties;
};

struct SemanticModel {
  std::vector<Structure> structures;
};

class SemanticAnalyzer {
 public:
  bool Analyze(const CompilationUnit& unit, SemanticModel& model,
               std::vector<Diagnostic>& diagnostics) const;
};
}  // namespace prism

#endif  // PRISM_FRONTEND_SEMANTIC_ANALYZER_H_
