#ifndef PRISM_FRONTEND_LEXER_H_
#define PRISM_FRONTEND_LEXER_H_

#include <string_view>
#include <cstddef>

#include "prism/frontend/token.h"

namespace prism {
class Lexer {
 public:
  explicit Lexer(std::string_view source);
  Token NextToken();

 private:
  char Advance();
  [[nodiscard]] char Peek() const;
  [[nodiscard]] char PeekNext() const;
  void SkipLineComment();
  bool SkipBlockComment();
  [[nodiscard]] Token MakeToken(TokenType type, SourceLocation start) const;
  [[nodiscard]] TokenType GetIdentifierType(std::string_view lexeme) const;

  std::string_view source_;
  std::size_t position_{0};
  std::size_t line_{1};
  std::size_t column_{1};
};
}  // namespace prism

#endif  // PRISM_FRONTEND_LEXER_H_
