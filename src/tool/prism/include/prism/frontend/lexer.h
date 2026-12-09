#ifndef PRISM_FRONTEND_LEXER_H_
#define PRISM_FRONTEND_LEXER_H_

#include "prism/frontend/token.h"

namespace prism {
class Lexer {
 public:
  explicit Lexer(StringView source);
  Token NextToken();

 private:
  char Advance();
  [[nodiscard]] char Peek() const;
  [[nodiscard]] char PeekNext() const;
  void SkipLineComment();
  bool SkipBlockComment();
  [[nodiscard]] Token MakeToken(TokenType type, SourceLocation start) const;
  [[nodiscard]] TokenType GetIdentifierType(StringView lexeme) const;

  StringView source_;
  Size position_{0};
  Size line_{1};
  Size column_{1};
};
}  // namespace prism

#endif  // PRISM_FRONTEND_LEXER_H_
