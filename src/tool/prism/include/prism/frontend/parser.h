#ifndef PRISM_FRONTEND_PARSER_H_
#define PRISM_FRONTEND_PARSER_H_

#include "prism/frontend/ast.h"
#include "prism/frontend/diagnostic.h"
#include "prism/frontend/lexer.h"

namespace prism {
class Parser {
 public:
  explicit Parser(Lexer& lexer);
  bool ParseCompilationUnit(CompilationUnit& unit,
                            Vector<Diagnostic>& diagnostics);

 private:
  void Advance();
  [[nodiscard]] bool Check(TokenType type) const;
  bool Match(TokenType type);
  bool Expect(TokenType type, const char* message,
              Vector<Diagnostic>& diagnostics);
  bool ParseStructure(StructureDeclaration& structure,
                      Vector<Diagnostic>& diagnostics);
  bool ParseProperty(PropertyDeclaration& property,
                     Vector<Diagnostic>& diagnostics);
  bool Error(const char* message, Vector<Diagnostic>& diagnostics);

  Lexer& lexer_;
  Token current_;
  Token previous_;
};
}  // namespace prism

#endif  // PRISM_FRONTEND_PARSER_H_
