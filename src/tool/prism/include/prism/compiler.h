#ifndef PRISM_COMPILER_H_
#define PRISM_COMPILER_H_

#include "prism/frontend/diagnostic.h"
#include "prism/frontend/semantic_analyzer.h"

namespace prism {
struct CompileResult {
  SemanticModel model;
  Vector<Diagnostic> diagnostics;

  [[nodiscard]] bool Succeeded() const { return diagnostics.IsEmpty(); }
};

class Compiler {
 public:
  [[nodiscard]] CompileResult Compile(StringView source) const;
};
}  // namespace prism

#endif  // PRISM_COMPILER_H_
