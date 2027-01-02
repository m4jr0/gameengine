// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "prism/frontend/lexer.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/ascii.h"
#include "spelling.h"

namespace prism {
namespace {
using ascii::IsDigit;
using ascii::IsIdentifierContinue;
using ascii::IsIdentifierStart;

struct Keyword {
  std::string_view name;
  TokenType type;
};

constexpr Keyword kKeywords[]{
    {spelling::kTrue, TokenType::kTrue},  {spelling::kFalse, TokenType::kFalse},
    {"extern", TokenType::kExtern},       {"import", TokenType::kImport},
    {"namespace", TokenType::kNamespace}, {"enum", TokenType::kEnum},
    {"struct", TokenType::kStruct},       {"property", TokenType::kProperty},
};

bool IsWhitespace(char value) {
  return value == ' ' || value == '\n' || value == '\t' || value == '\r';
}
}  // namespace

Lexer::Lexer(std::string_view source) : source_{source} {}

Token Lexer::NextToken() {
  for (;;) {
    while (IsWhitespace(Peek())) Advance();

    if (Peek() == '/' && PeekNext() == '/') {
      SkipLineComment();
      continue;
    }

    if (Peek() == '/' && PeekNext() == '*') {
      const SourceLocation start{position_, line_, column_};
      if (!SkipBlockComment()) return MakeToken(TokenType::kInvalid, start);
      continue;
    }

    break;
  }

  const SourceLocation start{position_, line_, column_};
  const char value{Peek()};

  if (value == '\0' && position_ >= source_.size()) {
    return MakeToken(TokenType::kEndOfFile, start);
  }

  if (IsDigit(value) || value == '-' || (value == '.' && IsDigit(PeekNext()))) {
    return ScanNumber(start);
  }

  switch (value) {
    case '"':
      return ScanString(start);

    case '@':
      Advance();
      return MakeToken(TokenType::kAt, start);

    case '&':
      Advance();
      if (Peek() != '&') return MakeToken(TokenType::kInvalid, start);
      Advance();
      return MakeToken(TokenType::kAndAnd, start);

    case '|':
      Advance();
      if (Peek() == '|') {
        Advance();
        return MakeToken(TokenType::kOrOr, start);
      }
      return MakeToken(TokenType::kPipe, start);

    case '=':
      Advance();
      if (Peek() == '=') {
        Advance();
        return MakeToken(TokenType::kEqualEqual, start);
      }
      return MakeToken(TokenType::kEqual, start);

    case '!':
      Advance();
      if (Peek() == '=') {
        Advance();
        return MakeToken(TokenType::kNotEqual, start);
      }
      return MakeToken(TokenType::kBang, start);

    case ':':
      Advance();
      return MakeToken(TokenType::kColon, start);

    case '.':
      Advance();
      return MakeToken(TokenType::kDot, start);

    case '(':
      Advance();
      return MakeToken(TokenType::kLeftParen, start);

    case ')':
      Advance();
      return MakeToken(TokenType::kRightParen, start);

    case '<':
      Advance();
      return MakeToken(TokenType::kLeftAngle, start);

    case '>':
      Advance();
      return MakeToken(TokenType::kRightAngle, start);

    case ',':
      Advance();
      return MakeToken(TokenType::kComma, start);

    case '{':
      Advance();
      return MakeToken(TokenType::kLeftBrace, start);

    case '}':
      Advance();
      return MakeToken(TokenType::kRightBrace, start);

    case ';':
      Advance();
      return MakeToken(TokenType::kSemicolon, start);

    default:
      break;
  }

  if (IsIdentifierStart(value)) {
    Advance();

    while (IsIdentifierContinue(Peek())) Advance();

    return MakeToken(
        GetIdentifierType(
            source_.substr(start.offset, position_ - start.offset)),
        start);
  }

  Advance();
  return MakeToken(TokenType::kInvalid, start);
}

Token Lexer::ScanString(SourceLocation start) {
  Advance();
  while (position_ < source_.size()) {
    const auto c{Advance()};
    if (c == '"') return MakeToken(TokenType::kString, start);
    if (c == '\n' || c == '\r') break;
    if (c == '\\' && position_ < source_.size()) Advance();
  }
  return MakeToken(TokenType::kInvalid, start);
}

Token Lexer::ScanNumber(SourceLocation start) {
  if (Peek() == '-') Advance();

  if (spelling::HasHexPrefix(source_.substr(position_))) {
    Advance();
    Advance();

    if (!ascii::IsHexDigit(Peek())) {
      return MakeToken(TokenType::kInvalid, start);
    }

    while (ascii::IsHexDigit(Peek())) Advance();
    return MakeToken(TokenType::kNumber, start);
  }

  bool has_digits{false};
  while (IsDigit(Peek())) {
    has_digits = true;
    Advance();
  }

  if (Peek() == '.') {
    Advance();
    while (IsDigit(Peek())) {
      has_digits = true;
      Advance();
    }
  }

  if (!has_digits) return MakeToken(TokenType::kInvalid, start);

  if (Peek() == 'e' || Peek() == 'E') {
    Advance();
    if (Peek() == '+' || Peek() == '-') Advance();
    if (!IsDigit(Peek())) return MakeToken(TokenType::kInvalid, start);
    while (IsDigit(Peek())) Advance();
  }

  return MakeToken(TokenType::kNumber, start);
}

char Lexer::Advance() {
  const char value{source_[position_++]};

  if (value == '\n') {
    ++line_;
    column_ = 1;
  } else {
    ++column_;
  }

  return value;
}

char Lexer::Peek() const {
  return position_ < source_.size() ? source_[position_] : '\0';
}

char Lexer::PeekNext() const {
  return position_ + 1 < source_.size() ? source_[position_ + 1] : '\0';
}

void Lexer::SkipLineComment() {
  Advance();
  Advance();
  while (position_ < source_.size() && Peek() != '\n') Advance();
}

bool Lexer::SkipBlockComment() {
  Advance();
  Advance();

  while (position_ < source_.size()) {
    if (Peek() == '*' && PeekNext() == '/') {
      Advance();
      Advance();
      return true;
    }

    Advance();
  }

  return false;
}

Token Lexer::MakeToken(TokenType type, SourceLocation start) const {
  return {
      .type = type,
      .lexeme = source_.substr(start.offset, position_ - start.offset),
      .span =
          {
              .start = start,
              .length = position_ - start.offset,
          },
  };
}

TokenType Lexer::GetIdentifierType(std::string_view lexeme) const {
  for (const auto& keyword : kKeywords) {
    if (lexeme == keyword.name) return keyword.type;
  }

  return TokenType::kIdentifier;
}
}  // namespace prism
