// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <utility>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/parser.h"

namespace prism {
Parser::Parser(Lexer& lexer) : lexer_{lexer} { Advance(); }

bool Parser::ParseCompilationUnit(CompilationUnit& unit,
                                  std::vector<Diagnostic>& diagnostics) {
  if (Match(TokenType::kNamespace)) {
    do {
      if (!Check(TokenType::kIdentifier)) {
        return Error("expected namespace identifier", diagnostics);
      }

      unit.namespace_segments.push_back(current_.lexeme);
      Advance();
    } while (Match(TokenType::kDot));

    if (!Expect(TokenType::kSemicolon, "expected ';'", diagnostics)) {
      return false;
    }
  }

  while (Match(TokenType::kImport)) {
    ImportDeclaration import{};
    import.span.start = previous_.span.start;

    do {
      if (!Check(TokenType::kIdentifier)) {
        return Error("expected import identifier", diagnostics);
      }

      import.segments.push_back(current_.lexeme);
      Advance();
    } while (Match(TokenType::kDot));

    if (!Expect(TokenType::kSemicolon, "expected ';'", diagnostics)) {
      return false;
    }

    unit.imports.push_back(std::move(import));
  }

  while (!Check(TokenType::kEndOfFile)) {
    if (Match(TokenType::kExtern)) {
      if (!Check(TokenType::kIdentifier) || current_.lexeme != "type") {
        return Error("expected 'type'", diagnostics);
      }

      Advance();

      if (!Check(TokenType::kIdentifier)) {
        return Error("expected external type name", diagnostics);
      }

      unit.external_types.push_back(current_.lexeme);
      Advance();

      if (!Expect(TokenType::kSemicolon, "expected ';'", diagnostics)) {
        return false;
      }

      continue;
    }

    StructureDeclaration structure{};

    if (!ParseStructure(structure, diagnostics)) {
      unit.structures.clear();
      return false;
    }

    unit.structures.push_back(std::move(structure));
  }

  return true;
}

void Parser::Advance() {
  previous_ = current_;
  current_ = lexer_.NextToken();
}

bool Parser::Check(TokenType type) const { return current_.type == type; }

bool Parser::Match(TokenType type) {
  if (!Check(type)) return false;
  Advance();
  return true;
}

bool Parser::Error(const char* message, std::vector<Diagnostic>& diagnostics) {
  diagnostics.push_back({
      .span = current_.span,
      .message = message,
  });

  return false;
}

bool Parser::Expect(TokenType type, const char* message,
                    std::vector<Diagnostic>& diagnostics) {
  if (!Match(type)) return Error(message, diagnostics);
  return true;
}

bool Parser::ParseStructure(StructureDeclaration& structure,
                            std::vector<Diagnostic>& diagnostics) {
  if (!Expect(TokenType::kStruct, "expected 'struct'", diagnostics)) {
    return false;
  }

  if (!Check(TokenType::kIdentifier)) {
    return Error("expected structure name", diagnostics);
  }

  structure.name = current_.lexeme;
  structure.span.start = previous_.span.start;
  Advance();

  if (!Expect(TokenType::kLeftBrace, "expected '{'", diagnostics)) {
    return false;
  }

  while (!Check(TokenType::kRightBrace)) {
    if (Check(TokenType::kEndOfFile)) {
      return Error("expected '}'", diagnostics);
    }

    PropertyDeclaration property{};
    if (!ParseProperty(property, diagnostics)) return false;

    structure.properties.push_back(property);
  }

  Advance();

  structure.span.length = previous_.span.start.offset + previous_.span.length -
                          structure.span.start.offset;

  return true;
}

bool Parser::ParseProperty(PropertyDeclaration& property,
                           std::vector<Diagnostic>& diagnostics) {
  if (!Expect(TokenType::kProperty, "expected 'property' or '}'",
              diagnostics)) {
    return false;
  }

  property.span.start = previous_.span.start;

  if (!Check(TokenType::kIdentifier)) {
    return Error("expected property type", diagnostics);
  }

  property.type = current_.lexeme;
  Advance();

  if (!Check(TokenType::kIdentifier)) {
    return Error("expected property name", diagnostics);
  }

  property.name = current_.lexeme;
  Advance();

  if (Match(TokenType::kEqual)) {
    if (!Check(TokenType::kNumber) && !Check(TokenType::kTrue) &&
        !Check(TokenType::kFalse)) {
      return Error("expected default literal", diagnostics);
    }

    property.default_value = current_.lexeme;
    property.default_span = current_.span;
    Advance();
  }

  if (!Expect(TokenType::kSemicolon, "expected ';'", diagnostics)) {
    return false;
  }

  property.span.length = previous_.span.start.offset + previous_.span.length -
                         property.span.start.offset;

  return true;
}
}  // namespace prism
