#ifndef PRISM_FRONTEND_TOKEN_H_
#define PRISM_FRONTEND_TOKEN_H_

#include "prism/core/string.h"
#include "prism/frontend/source_location.h"

namespace prism {
enum class TokenType {
  kIdentifier,
  kStruct,
  kProperty,
  kLeftBrace,
  kRightBrace,
  kSemicolon,
  kEndOfFile,
  kInvalid,
};

struct Token {
  TokenType type{TokenType::kInvalid};
  StringView lexeme{};
  SourceSpan span{};
};
}  // namespace prism

#endif  // PRISM_FRONTEND_TOKEN_H_
