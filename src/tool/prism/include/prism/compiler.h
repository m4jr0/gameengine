#ifndef PRISM_COMPILER_H_
#define PRISM_COMPILER_H_

#include <vector>
#include <string_view>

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
