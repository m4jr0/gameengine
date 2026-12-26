// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "prism/compiler.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/ast.h"
#include "prism/frontend/lexer.h"
#include "prism/frontend/parser.h"
#include "prism/frontend/semantic_analyzer.h"
#include "prism/semantic/symbol_table.h"

namespace prism {
namespace {
bool ResolveImports(const CompilationUnit& unit, const ImportResolver& resolver,
                    std::vector<Symbol>& imports,
                    std::vector<Diagnostic>& diagnostics) {
  SymbolTable symbols{};
  for (const auto& declaration : unit.imports) {
    Symbol imported{};
    const bool valid{resolver && resolver(declaration.segments, imported) &&
                     symbols.Register(imported)};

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

CompileResult Compile(std::string_view source, const ImportResolver& resolver) {
  CompileResult result{};
  Lexer lexer{source};
  Parser parser{lexer};
  CompilationUnit unit{};

  if (!parser.ParseCompilationUnit(unit, result.diagnostics)) {
    return result;
  }

  return CompileUnit(unit, resolver);
}

CompileResult CompileUnit(const CompilationUnit& unit,
                          const ImportResolver& resolver) {
  CompileResult result{};
  std::vector<Symbol> imports{};
  imports.reserve(unit.imports.size());

  if (!ResolveImports(unit, resolver, imports, result.diagnostics)) {
    return result;
  }

  Analyze(unit, result.model, result.diagnostics, imports);
  return result;
}
}  // namespace prism
