// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "prism/frontend/parser.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <nlohmann/json.hpp>
#include <utility>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/property_relation.h"

namespace prism {
Parser::Parser(Lexer& lexer) : lexer_{lexer} { Advance(); }

bool Parser::ParseCompilationUnit(CompilationUnit& unit,
                                  std::vector<Diagnostic>& diagnostics) {
  mode_ = Mode::kFull;
  return ParseUnit(unit, diagnostics);
}

bool Parser::ParseDeclarationIndex(DeclarationIndex& index,
                                   std::vector<Diagnostic>& diagnostics) {
  mode_ = Mode::kDeclarations;
  CompilationUnit unit{};
  if (!ParseUnit(unit, diagnostics)) return false;

  index.namespace_segments = std::move(unit.namespace_segments);
  index.declarations.clear();
  index.declarations.reserve(
      unit.enums.size() +
      unit.structures.size() +
      unit.external_types.size() +
      unit.external_constants.size());

  const auto collect{[&](const auto& declarations, bool is_external) {
    for (const auto& declaration : declarations) {
      index.declarations.push_back({
          .name = declaration.name,
          .is_external = is_external,
      });
    }
  }};

  collect(unit.enums, false);
  collect(unit.structures, false);
  collect(unit.external_types, true);
  collect(unit.external_constants, true);
  return true;
}

bool Parser::ParseUnit(CompilationUnit& unit,
                       std::vector<Diagnostic>& diagnostics) {
  return ParseNamespace(unit, diagnostics) && ParseImports(unit, diagnostics) &&
         ParseDeclarations(unit, diagnostics);
}

bool Parser::ParseQualifiedName(std::vector<std::string_view>& segments,
                                const char* message,
                                std::vector<Diagnostic>& diagnostics) {
  do {
    if (!Check(TokenType::kIdentifier)) return Error(message, diagnostics);
    segments.push_back(current_.lexeme);
    Advance();
  } while (Match(TokenType::kDot));

  return Expect(TokenType::kSemicolon, "expected ';'", diagnostics);
}

bool Parser::ParseNamespace(CompilationUnit& unit,
                            std::vector<Diagnostic>& diagnostics) {
  if (!Match(TokenType::kNamespace)) return true;
  return ParseQualifiedName(unit.namespace_segments,
                            "expected namespace identifier", diagnostics);
}

bool Parser::ParseImports(CompilationUnit& unit,
                          std::vector<Diagnostic>& diagnostics) {
  while (Match(TokenType::kImport)) {
    ImportDeclaration import{};
    import.span.start = previous_.span.start;

    if (!ParseQualifiedName(import.segments, "expected import identifier",
                            diagnostics)) {
      return false;
    }

    import.span.length = previous_.span.start.offset + previous_.span.length -
                         import.span.start.offset;

    if (mode_ == Mode::kFull) unit.imports.push_back(std::move(import));
  }

  return true;
}

bool Parser::ParseExternalConstant(CompilationUnit& unit,
                                   std::vector<Diagnostic>& diagnostics) {
  ExternalConstantDeclaration declaration{};
  declaration.span = current_.span;

  Advance();
  if (!Check(TokenType::kIdentifier)) {
    return Error("expected constant type", diagnostics);
  }

  declaration.type = current_.lexeme;

  Advance();
  if (!Check(TokenType::kIdentifier)) {
    return Error("expected constant name", diagnostics);
  }

  declaration.name = current_.lexeme;

  Advance();
  if (!Expect(TokenType::kSemicolon, "expected ';'", diagnostics)) {
    return false;
  }

  unit.external_constants.push_back(declaration);
  return true;
}

bool Parser::ParseIdentifierList(
    std::vector<std::string_view>& parameters,
    std::vector<Diagnostic>& diagnostics) {
  if (!Expect(TokenType::kLeftParen, "expected '('", diagnostics)) return false;

  if (!Check(TokenType::kRightParen)) {
    do {
      if (!Check(TokenType::kIdentifier)) {
        return Error("expected identifier", diagnostics);
      }

      if (mode_ == Mode::kFull) parameters.push_back(current_.lexeme);
      Advance();
    } while (Match(TokenType::kComma));
  }

  return Expect(TokenType::kRightParen, "expected ')'", diagnostics);
}

bool Parser::ParseConstructorArguments(PropertyDeclaration& property,
                                       std::vector<Diagnostic>& diagnostics) {
  property.default_is_constructor = true;

  if (!Check(TokenType::kRightParen)) {
    do {
      if (!Check(TokenType::kNumber) && !Check(TokenType::kTrue) &&
          !Check(TokenType::kFalse)) {
        return Error("expected constructor argument literal", diagnostics);
      }

      if (mode_ == Mode::kFull) {
        property.constructor_arguments.push_back(current_.lexeme);
      }

      Advance();
    } while (Match(TokenType::kComma));
  }

  return Expect(TokenType::kRightParen, "expected ')'", diagnostics);
}

bool Parser::ParseGenericParameters(ExternalTypeDeclaration& declaration,
                                    std::vector<Diagnostic>& diagnostics) {
  if (Match(TokenType::kLeftAngle)) {
    do {
      if (!Check(TokenType::kIdentifier)) {
        return Error("expected type parameter name", diagnostics);
      }

      GenericParameterDeclaration parameter{.name = current_.lexeme,
                                            .span = current_.span};
      Advance();

      if (Check(TokenType::kIdentifier)) {
        parameter.value_type = parameter.name;
        parameter.name = current_.lexeme;
        Advance();
      }

      if (mode_ == Mode::kFull) {
        declaration.type_parameters.push_back(parameter);
      }
    } while (Match(TokenType::kComma));

    if (!Expect(TokenType::kRightAngle, "expected '>'", diagnostics)) {
      return false;
    }
  }

  return true;
}

bool Parser::ParseExternalType(CompilationUnit& unit,
                               std::vector<Diagnostic>& diagnostics) {
  if (!Check(TokenType::kIdentifier) || current_.lexeme != "type") {
    return Error("expected 'type'", diagnostics);
  }

  Advance();

  if (!Check(TokenType::kIdentifier)) {
    return Error("expected external type name", diagnostics);
  }

  ExternalTypeDeclaration declaration{.name = current_.lexeme,
                                      .span = current_.span};

  Advance();

  if (!ParseGenericParameters(declaration, diagnostics)) return false;

  if (Match(TokenType::kLeftBrace)) {
    while (!Check(TokenType::kRightBrace)) {
      if (!Check(TokenType::kIdentifier) || current_.lexeme != "constructor") {
        return Error("expected constructor declaration", diagnostics);
      }

      Advance();
      std::vector<std::string_view> parameters{};

      if (!ParseIdentifierList(parameters, diagnostics) ||
          !Expect(TokenType::kSemicolon, "expected ';'", diagnostics)) {
        return false;
      }

      if (mode_ == Mode::kFull) {
        declaration.constructors.push_back(std::move(parameters));
      }
    }

    Advance();
  } else if (!Expect(TokenType::kSemicolon, "expected ';'", diagnostics)) {
    return false;
  }

  unit.external_types.push_back(std::move(declaration));
  return true;
}

bool Parser::ParseDeclarations(CompilationUnit& unit,
                               std::vector<Diagnostic>& diagnostics) {
  const auto parse_external{[&]() -> bool {
    if (Check(TokenType::kIdentifier) && current_.lexeme == "const") {
      return ParseExternalConstant(unit, diagnostics);
    }

    return ParseExternalType(unit, diagnostics);
  }};

  while (!Check(TokenType::kEndOfFile)) {
    if (Match(TokenType::kAt)) {
      if (current_.lexeme == "meta") {
        StructureDeclaration structure{};
        do {
          if (!ParseMetadata(structure.metadata, diagnostics)) return false;
        } while (Match(TokenType::kAt));
        if (!ParseStructure(structure, diagnostics)) return false;
        unit.structures.push_back(std::move(structure));
        continue;
      }

      const bool sized{current_.lexeme == "sized"};
      if (!sized && current_.lexeme != "components")
        return Error("expected @meta, @sized or @components", diagnostics);

      Advance();
      std::vector<std::string_view> components{};
      if (!sized && !ParseIdentifierList(components, diagnostics)) return false;
      if (!sized && mode_ == Mode::kFull && components.size() < 2)
        return Error("expected a scalar type and component names", diagnostics);
      if (!Expect(
              TokenType::kExtern, "expected 'extern type' after annotation",
              diagnostics) ||
          !ParseExternalType(unit, diagnostics)) {
        return false;
      }

      unit.external_types.back().is_sized = sized;
      unit.external_types.back().components = std::move(components);
      continue;
    }

    if (Match(TokenType::kExtern)) {
      if (!parse_external()) return false;
      continue;
    }

    if (Match(TokenType::kEnum)) {
      EnumDeclaration declaration{};
      if (!ParseEnum(declaration, diagnostics)) return false;
      unit.enums.push_back(std::move(declaration));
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

bool Parser::ParseEnum(
    EnumDeclaration& declaration, std::vector<Diagnostic>& diagnostics) {
  declaration.span = current_.span;
  declaration.name = current_.lexeme;
  if (!Expect(TokenType::kIdentifier, "expected enum name", diagnostics) ||
      !Expect(
          TokenType::kColon, "expected ':' before enum storage type",
          diagnostics))
    return false;
  declaration.underlying = current_.lexeme;
  if (!Expect(
          TokenType::kIdentifier, "expected enum storage type", diagnostics) ||
      !Expect(
          TokenType::kLeftBrace, "expected '{' after enum type", diagnostics))
    return false;

  while (!Match(TokenType::kRightBrace)) {
    EnumMemberDeclaration member{};
    if (Match(TokenType::kAt)) {
      if (current_.lexeme == "alias") {
        if (!ParseAlias(member.alias, diagnostics)) return false;
      } else if (current_.lexeme == "reserved") {
        member.is_reserved = true;
        Advance();
      } else {
        return Error(
            "expected @alias or @reserved on enum member", diagnostics);
      }
    }

    member.span = current_.span;
    member.name = current_.lexeme;
    if (!Expect(TokenType::kIdentifier, "expected enum member", diagnostics) ||
        !Expect(TokenType::kEqual, "expected explicit enum value", diagnostics))
      return false;
    member.value = current_.lexeme;
    if (!Expect(
            TokenType::kNumber, "expected integer enum value", diagnostics) ||
        !Expect(
            TokenType::kSemicolon, "expected ';' after enum member",
            diagnostics))
      return false;
    if (mode_ == Mode::kFull) declaration.members.push_back(std::move(member));
  }
  return true;
}

bool Parser::ParseMetadata(
    Metadata& metadata, std::vector<Diagnostic>& diagnostics) {
  if (current_.lexeme != "meta")
    return Error("expected @meta on a structure", diagnostics);
  Advance();
  std::string key{};
  std::string value{};
  if (!Expect(TokenType::kLeftParen, "expected '(' after @meta", diagnostics) ||
      !ParseString(key, diagnostics))
    return false;
  if (!Metadata::IsValidKey(key))
    return Error("invalid metadata key", diagnostics);
  if (Match(TokenType::kComma) && !ParseString(value, diagnostics))
    return false;
  if (value.find('\0') != std::string::npos)
    return Error("metadata cannot contain a null character", diagnostics);
  if (!Expect(
          TokenType::kRightParen, "expected ')' after metadata", diagnostics))
    return false;
  if (!metadata.entries.emplace(std::move(key), std::move(value)).second)
    return Error("duplicate metadata key", diagnostics);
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

    if (mode_ == Mode::kFull) {
      structure.properties.push_back(std::move(property));
    }
  }

  Advance();

  structure.span.length = previous_.span.start.offset + previous_.span.length -
                          structure.span.start.offset;

  return true;
}

bool Parser::ParseTypeExpression(TypeExpression& type,
                                 std::vector<Diagnostic>& diagnostics) {
  if (!Check(TokenType::kIdentifier)) {
    return Error("expected type identifier", diagnostics);
  }

  type.name = current_.lexeme;
  type.span.start = current_.span.start;
  Advance();

  if (Match(TokenType::kLeftAngle)) {
    do {
      TypeExpression argument{};

      if (Check(TokenType::kNumber)) {
        argument.name = current_.lexeme;
        argument.span = current_.span;
        argument.is_value = true;
        Advance();
      } else if (!ParseTypeExpression(argument, diagnostics)) {
        return false;
      }

      if (mode_ == Mode::kFull) {
        type.arguments.push_back(std::move(argument));
      }
    } while (Match(TokenType::kComma));

    if (!Expect(TokenType::kRightAngle, "expected '>'", diagnostics)) {
      return false;
    }
  }

  type.span.length = previous_.span.start.offset + previous_.span.length -
                     type.span.start.offset;
  return true;
}

bool Parser::ParseString(
    std::string& value, std::vector<Diagnostic>& diagnostics) {
  if (!Check(TokenType::kString))
    return Error("expected a quoted string", diagnostics);
  // JSON list initialization wraps a single string in an array.
  const auto decoded = nlohmann::json::parse(current_.lexeme, nullptr, false);
  if (!decoded.is_string())
    return Error("invalid UTF-8 string or escape", diagnostics);
  value = decoded.get<std::string>();
  Advance();
  return true;
}

bool Parser::ParseAuthoring(
    PropertyAuthoring& authoring, std::vector<Diagnostic>& diagnostics) {
  if (current_.lexeme == "required") {
    if (authoring.is_required) return Error("duplicate @required", diagnostics);
    authoring.is_required = true;
    Advance();
    if (Check(TokenType::kLeftParen))
      return Error("@required takes no arguments", diagnostics);
    return true;
  }

  if (!authoring.alias.empty()) return Error("duplicate @alias", diagnostics);
  return ParseAlias(authoring.alias, diagnostics);
}

bool Parser::ParseAlias(
    std::string& alias, std::vector<Diagnostic>& diagnostics) {
  Advance();
  if (!Expect(
          TokenType::kLeftParen, "expected '(' after @alias", diagnostics) ||
      !ParseString(alias, diagnostics))
    return false;
  if (!PropertyAuthoring::IsValidAlias(alias))
    return Error("expected an identifier as @alias", diagnostics);
  return Expect(
      TokenType::kRightParen, "expected ')' after alias", diagnostics);
}

bool Parser::ParseMessage(
    PropertyDeclaration& property, std::vector<Diagnostic>& diagnostics) {
  if (mode_ == Mode::kFull &&
      (property.annotations.empty() ||
       !property.annotations.back().message.text.empty()))
    return Error(
        "@message must follow one unannotated constraint", diagnostics);

  if (!Expect(
          TokenType::kLeftParen, "expected '(' after @message", diagnostics))
    return false;
  ConstraintMessage message{};
  if (!ParseString(message.text, diagnostics)) return false;
  if (Match(TokenType::kComma)) {
    if (!ParseString(message.key, diagnostics)) return false;
    if (message.key.empty()) return Error("empty message key", diagnostics);
  }
  if (!message.IsValid())
    return Error("invalid or oversized validation message or key", diagnostics);
  if (!Expect(
          TokenType::kRightParen, "expected ')' after message", diagnostics))
    return false;
  if (mode_ == Mode::kFull)
    property.annotations.back().message = std::move(message);
  return true;
}

bool Parser::ParseAnnotation(PropertyDeclaration& property,
                             std::vector<Diagnostic>& diagnostics) {
  PropertyAnnotation annotation{};
  annotation.span.start = previous_.span.start;
  if (!Check(TokenType::kIdentifier)) {
    return Error("expected annotation name after '@'", diagnostics);
  }

  annotation.name = current_.lexeme;
  Advance();
  if (annotation.name == "message") return ParseMessage(property, diagnostics);
  if (Match(TokenType::kLeftParen)) {
    do {
      if (!Check(TokenType::kNumber) && !Check(TokenType::kIdentifier)) {
        return Error("expected number or property name", diagnostics);
      }

      const auto argument{current_};
      Advance();
      if (Match(TokenType::kDot)) {
        const auto* relation{FindRelation(annotation.name)};
        if (!relation || !IsConditional(relation->rule) ||
            (mode_ == Mode::kFull && annotation.arguments.size() != 1) ||
            argument.type != TokenType::kIdentifier ||
            !Check(TokenType::kIdentifier))
          return Error("expected a qualified enum condition", diagnostics);
        annotation.enum_qualifier = argument.lexeme;
        if (mode_ == Mode::kFull)
          annotation.arguments.push_back(current_.lexeme);
        Advance();
      } else if (mode_ == Mode::kFull) {
        annotation.arguments.push_back(argument.lexeme);
      }
    } while (Match(TokenType::kComma));

    if (!Expect(TokenType::kRightParen, "expected ')'", diagnostics)) {
      return false;
    }
  }

  if (mode_ == Mode::kFull) {
    annotation.span.length = previous_.span.start.offset + previous_.span.length -
                             annotation.span.start.offset;
    property.annotations.push_back(std::move(annotation));
  }

  return true;
}

bool Parser::ParseProperty(PropertyDeclaration& property,
                           std::vector<Diagnostic>& diagnostics) {
  bool follows_constraint{false};
  while (Match(TokenType::kAt)) {
    if (current_.lexeme == "meta") {
      if (!ParseMetadata(property.metadata, diagnostics)) return false;
      follows_constraint = false;
      continue;
    }
    if (current_.lexeme == "alias" || current_.lexeme == "required") {
      if (!ParseAuthoring(property.authoring, diagnostics)) return false;
      follows_constraint = false;
      continue;
    }

    const bool is_message{current_.lexeme == "message"};
    if (is_message && !follows_constraint)
      return Error(
          "@message must immediately follow a constraint", diagnostics);
    if (!ParseAnnotation(property, diagnostics)) return false;
    follows_constraint = !is_message;
  }

  if (!Expect(TokenType::kProperty, "expected 'property' or '}'",
              diagnostics)) {
    return false;
  }

  property.span.start = previous_.span.start;

  if (!ParseTypeExpression(property.type, diagnostics)) return false;

  if (!Check(TokenType::kIdentifier)) {
    return Error("expected property name", diagnostics);
  }

  property.name = current_.lexeme;
  Advance();

  if (Match(TokenType::kEqual)) {
    if (!Check(TokenType::kNumber) && !Check(TokenType::kTrue) &&
        !Check(TokenType::kFalse) && !Check(TokenType::kIdentifier)) {
      return Error("expected default literal", diagnostics);
    }

    property.default_is_identifier = Check(TokenType::kIdentifier);
    property.default_value = current_.lexeme;
    property.default_span = current_.span;
    Advance();

    if (property.default_is_identifier && Match(TokenType::kDot)) {
      property.default_qualifier = property.default_value;
      property.default_value = current_.lexeme;
      if (!Expect(TokenType::kIdentifier, "expected enum member", diagnostics))
        return false;
    } else if (property.default_is_identifier && Match(TokenType::kLeftParen)) {
      if (!ParseConstructorArguments(property, diagnostics)) return false;
    }
  }

  if (!Expect(TokenType::kSemicolon, "expected ';'", diagnostics)) {
    return false;
  }

  property.span.length = previous_.span.start.offset + previous_.span.length -
                         property.span.start.offset;

  return true;
}
}  // namespace prism
