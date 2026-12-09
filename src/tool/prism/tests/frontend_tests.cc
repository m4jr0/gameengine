#include "prism/frontend/ast.h"
#include "prism/frontend/lexer.h"
#include "prism/frontend/parser.h"

#include <cstdio>

bool TestFrontend() {
  prism::Lexer lexer{"// hi\nstruct Foo { /* block\ncomment */ property u32 id; }"};
  const prism::TokenType types[]{
      prism::TokenType::kStruct, prism::TokenType::kIdentifier,
      prism::TokenType::kLeftBrace, prism::TokenType::kProperty,
      prism::TokenType::kIdentifier, prism::TokenType::kIdentifier,
      prism::TokenType::kSemicolon, prism::TokenType::kRightBrace,
      prism::TokenType::kEndOfFile};
  for (const auto type : types) {
    if (lexer.NextToken().type != type) return false;
  }

  prism::Lexer parser_lexer{"struct Foo { property u32 id; }"};
  prism::Parser parser{parser_lexer};
  prism::CompilationUnit unit{};
  prism::Vector<prism::Diagnostic> diagnostics{};
  if (!parser.ParseCompilationUnit(unit, diagnostics) ||
      unit.structures.GetSize() != 1 ||
      !unit.structures[0].name.Equals("Foo") ||
      unit.structures[0].properties.GetSize() != 1 ||
      !unit.structures[0].properties[0].name.Equals("id")) return false;

  prism::Lexer invalid_lexer{"struct Foo { /* unterminated"};
  prism::Parser invalid_parser{invalid_lexer};
  prism::CompilationUnit invalid_unit{};
  prism::Vector<prism::Diagnostic> errors{};
  return !invalid_parser.ParseCompilationUnit(invalid_unit, errors) &&
         !errors.IsEmpty() && invalid_unit.structures.IsEmpty();
}
