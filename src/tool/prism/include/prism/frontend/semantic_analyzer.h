#ifndef PRISM_FRONTEND_SEMANTIC_ANALYZER_H_
#define PRISM_FRONTEND_SEMANTIC_ANALYZER_H_

#include "prism/frontend/ast.h"
#include "prism/frontend/diagnostic.h"

namespace prism {
enum class PrimitiveType {
  kBool, kS8, kS16, kS32, kS64, kU8, kU16, kU32, kU64, kF32, kF64
};

struct Property {
  String name;
  PrimitiveType type{};
};

struct Structure {
  String name;
  Vector<Property> properties;
};

struct SemanticModel {
  Vector<Structure> structures;
};

class SemanticAnalyzer {
 public:
  bool Analyze(const CompilationUnit& unit, SemanticModel& model,
               Vector<Diagnostic>& diagnostics) const;
};
}  // namespace prism

#endif  // PRISM_FRONTEND_SEMANTIC_ANALYZER_H_
