// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_PARSER_H_
#define PRISM_FRONTEND_PARSER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/ast.h"
#include "prism/frontend/diagnostic.h"
#include "prism/frontend/lexer.h"

namespace prism {
class Parser {
 public:
  explicit Parser(Lexer& lexer);

  bool ParseCompilationUnit(CompilationUnit& unit,
                            std::vector<Diagnostic>& diagnostics);

 private:
  void Advance();

  [[nodiscard]] bool Check(TokenType type) const;
  bool Match(TokenType type);
  bool Expect(TokenType type, const char* message,
              std::vector<Diagnostic>& diagnostics);

  bool ParseStructure(StructureDeclaration& structure,
                      std::vector<Diagnostic>& diagnostics);
  bool ParseProperty(PropertyDeclaration& property,
                     std::vector<Diagnostic>& diagnostics);

  bool Error(const char* message, std::vector<Diagnostic>& diagnostics);

  Lexer& lexer_;
  Token current_;
  Token previous_;
};
}  // namespace prism

#endif  // PRISM_FRONTEND_PARSER_H_
