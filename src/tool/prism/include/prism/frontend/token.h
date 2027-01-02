// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_TOKEN_H_
#define PRISM_FRONTEND_TOKEN_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/source_location.h"

namespace prism {
enum class TokenType {
  kIdentifier,
  kNumber,
  kString,
  kTrue,
  kFalse,
  kAt,
  kPipe,
  kAndAnd,
  kOrOr,
  kBang,
  kEqual,
  kEqualEqual,
  kNotEqual,
  kNamespace,
  kImport,
  kExtern,
  kDot,
  kEnum,
  kColon,
  kStruct,
  kProperty,
  kLeftParen,
  kRightParen,
  kComma,
  kLeftAngle,
  kRightAngle,
  kLeftBrace,
  kRightBrace,
  kSemicolon,
  kEndOfFile,
  kInvalid,
};

struct Token {
  TokenType type{TokenType::kInvalid};
  std::string_view lexeme{};
  SourceSpan span{};
};
}  // namespace prism

#endif  // PRISM_FRONTEND_TOKEN_H_
