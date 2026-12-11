// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/compiler.h"
#include "prism/frontend/ast.h"
#include "prism/frontend/lexer.h"
#include "prism/frontend/parser.h"
#include "prism/frontend/semantic_analyzer.h"

namespace prism {
CompileResult Compiler::Compile(std::string_view source) const {
  CompileResult result{};
  Lexer lexer{source};
  Parser parser{lexer};
  CompilationUnit unit{};

  if (!parser.ParseCompilationUnit(unit, result.diagnostics)) return result;

  constexpr SemanticAnalyzer analyzer{};
  analyzer.Analyze(unit, result.model, result.diagnostics);
  return result;
}
}  // namespace prism
