// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "prism/compiler.h"
#include "prism/frontend/ast.h"
#include "prism/frontend/lexer.h"
#include "prism/frontend/parser.h"
#include "prism/frontend/semantic_analyzer.h"

namespace prism {
namespace {
bool ResolveImports(const CompilationUnit& unit, const ImportResolver& resolver,
                    std::vector<DeclaredType>& imports,
                    std::vector<Diagnostic>& diagnostics) {
  for (const auto& declaration : unit.imports) {
    DeclaredType imported{};
    PrimitiveType primitive{};
    bool valid = resolver && resolver(declaration.segments, imported) &&
                 !ResolvePrimitive(imported.name, primitive);

    for (const auto& previous : imports) {
      if (previous.name == imported.name) valid = false;
    }

    if (!valid) {
      diagnostics.push_back({
          .span = declaration.span,
          .message = "unresolved or ambiguous import",
      });

      return false;
    }

    imports.push_back(std::move(imported));
  }

  return true;
}
}  // namespace

CompileResult Compiler::Compile(std::string_view source,
                                const ImportResolver& resolver) const {
  CompileResult result{};
  Lexer lexer{source};
  Parser parser{lexer};
  CompilationUnit unit{};

  if (!parser.ParseCompilationUnit(unit, result.diagnostics)) return result;

  std::vector<DeclaredType> imports{};
  if (!ResolveImports(unit, resolver, imports, result.diagnostics)) {
    return result;
  }

  constexpr SemanticAnalyzer analyzer{};
  analyzer.Analyze(unit, result.model, result.diagnostics, imports);
  return result;
}
}  // namespace prism
