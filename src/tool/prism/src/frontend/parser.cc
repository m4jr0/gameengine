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
#include "spelling.h"

namespace prism {
namespace {
// Prism quoted strings use JSON escapes. Decode one token and validate UTF-8
// here so aliases, metadata and messages accept exactly the same literals.
bool DecodeStringLiteral(std::string_view literal, std::string& value) {
  // Braced initialization of a JSON value would wrap the string in an array.
  auto decoded = nlohmann::json::parse(literal, nullptr, false);
  if (!decoded.is_string()) return false;
  value = std::move(decoded.get_ref<std::string&>());
  return true;
}

bool IsLiteral(TokenType type) {
  return type == TokenType::kNumber ||
         type == TokenType::kTrue ||
         type == TokenType::kFalse;
}
}  // namespace

Parser::Parser(Lexer& lexer) : lexer_{lexer} { Advance(); }

bool Parser::ParseCompilationUnit(
    CompilationUnit& unit, std::vector<Diagnostic>& diagnostics) {
  mode_ = Mode::kFull;
  return ParseUnit(unit, diagnostics);
}

bool Parser::ParseDeclarationIndex(
    DeclarationIndex& index, std::vector<Diagnostic>& diagnostics) {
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

bool Parser::ParseUnit(
    CompilationUnit& unit, std::vector<Diagnostic>& diagnostics) {
  return ParseNamespace(unit, diagnostics) &&
         ParseImports(unit, diagnostics) &&
         ParseDeclarations(unit, diagnostics);
}

bool Parser::ParseQualifiedName(
    std::vector<std::string_view>& segments, const char* message,
    std::vector<Diagnostic>& diagnostics) {
  do {
    if (!Check(TokenType::kIdentifier)) return Error(message, diagnostics);
    segments.push_back(current_.lexeme);
    Advance();
  } while (Match(TokenType::kDot));

  return Expect(TokenType::kSemicolon, "expected ';'", diagnostics);
}

bool Parser::ParseNamespace(
    CompilationUnit& unit, std::vector<Diagnostic>& diagnostics) {
  if (!Match(TokenType::kNamespace)) return true;
  return ParseQualifiedName(
      unit.namespace_segments, "expected namespace identifier", diagnostics);
}

bool Parser::ParseImports(
    CompilationUnit& unit, std::vector<Diagnostic>& diagnostics) {
  while (Match(TokenType::kImport)) {
    ImportDeclaration import{};
    import.span.start = previous_.span.start;

    if (!ParseQualifiedName(
            import.segments, "expected import identifier", diagnostics)) {
      return false;
    }

    FinishSpan(import.span);

    if (mode_ == Mode::kFull) unit.imports.push_back(std::move(import));
  }

  return true;
}

bool Parser::ParseExternalConstant(
    CompilationUnit& unit, std::vector<Diagnostic>& diagnostics) {
  ExternalConstantDeclaration declaration{.span = current_.span};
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

bool Parser::ParseConstructorArguments(
    PropertyDeclaration& property, std::vector<Diagnostic>& diagnostics) {
  property.default_is_constructor = true;

  if (!Check(TokenType::kRightParen)) {
    do {
      if (!IsLiteral(current_.type)) {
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

bool Parser::ParseGenericParameters(
    ExternalTypeDeclaration& declaration,
    std::vector<Diagnostic>& diagnostics) {
  if (Match(TokenType::kLeftAngle)) {
    do {
      if (!Check(TokenType::kIdentifier)) {
        return Error("expected type parameter name", diagnostics);
      }

      GenericParameterDeclaration parameter{
          .name = current_.lexeme, .span = current_.span};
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

bool Parser::ParseExternalType(
    ExternalTypeDeclaration declaration, CompilationUnit& unit,
    std::vector<Diagnostic>& diagnostics) {
  if (!Check(TokenType::kIdentifier) || current_.lexeme != spelling::kType) {
    return Error("expected 'type'", diagnostics);
  }

  Advance();

  if (!Check(TokenType::kIdentifier)) {
    return Error("expected external type name", diagnostics);
  }

  declaration.name = current_.lexeme;
  declaration.span = current_.span;

  Advance();

  if (!ParseGenericParameters(declaration, diagnostics)) return false;

  if (Match(TokenType::kLeftBrace)) {
    while (!Check(TokenType::kRightBrace)) {
      if (!Check(TokenType::kIdentifier) ||
          current_.lexeme != spelling::kConstructor) {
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

bool Parser::ParseDeclarations(
    CompilationUnit& unit, std::vector<Diagnostic>& diagnostics) {
  while (!Check(TokenType::kEndOfFile)) {
    if (!ParseDeclaration(unit, diagnostics)) return false;
  }

  return true;
}

bool Parser::ParseDeclaration(
    CompilationUnit& unit, std::vector<Diagnostic>& diagnostics) {
  if (Match(TokenType::kEnum)) return ParseEnum(unit, diagnostics);

  if (Match(TokenType::kExtern)) {
    if (Check(TokenType::kIdentifier) && current_.lexeme == spelling::kConst) {
      return ParseExternalConstant(unit, diagnostics);
    }

    return ParseExternalType({}, unit, diagnostics);
  }

  if (Match(TokenType::kAt)) {
    if (current_.lexeme == spelling::kFlags) {
      Advance();

      if (!Expect(
              TokenType::kEnum, "expected enum after @flags", diagnostics)) {
        return false;
      }

      return ParseEnum(unit, diagnostics, true);
    }

    if (current_.lexeme == spelling::kMeta) {
      return ParseAnnotatedStructure(unit, diagnostics);
    }

    return ParseAnnotatedExternalType(unit, diagnostics);
  }

  if (!ParseStructure({}, unit, diagnostics)) {
    unit.structures.clear();
    return false;
  }

  return true;
}

bool Parser::ParseAnnotatedStructure(
    CompilationUnit& unit, std::vector<Diagnostic>& diagnostics) {
  Metadata metadata{};
  do {
    if (!ParseMetadata(metadata, diagnostics)) return false;
  } while (Match(TokenType::kAt));

  return ParseStructure(std::move(metadata), unit, diagnostics);
}

bool Parser::ParseAnnotatedExternalType(
    CompilationUnit& unit, std::vector<Diagnostic>& diagnostics) {
  ExternalTypeDeclaration declaration{};
  if (current_.lexeme == spelling::kSized) {
    declaration.is_sized = true;
    Advance();
  } else if (current_.lexeme == spelling::kComponents) {
    Advance();
    if (!ParseIdentifierList(declaration.components, diagnostics)) return false;

    // The declaration index skips identifier storage.
    if (mode_ == Mode::kFull && declaration.components.size() < 2) {
      return Error("expected a scalar type and component names", diagnostics);
    }
  } else {
    return Error("expected @meta, @flags, @sized or @components", diagnostics);
  }

  if (!Expect(
          TokenType::kExtern, "expected 'extern type' after annotation",
          diagnostics)) {
    return false;
  }

  return ParseExternalType(std::move(declaration), unit, diagnostics);
}

void Parser::Advance() {
  previous_ = current_;
  current_ = lexer_.NextToken();
}

void Parser::FinishSpan(SourceSpan& span) const {
  const auto end{previous_.span.start.offset + previous_.span.length};
  span.length = end - span.start.offset;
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

bool Parser::Expect(
    TokenType type, const char* message, std::vector<Diagnostic>& diagnostics) {
  if (!Match(type)) return Error(message, diagnostics);
  return true;
}

bool Parser::ParseEnum(
    CompilationUnit& unit, std::vector<Diagnostic>& diagnostics,
    bool is_flags) {
  EnumDeclaration declaration{
      .is_flags = is_flags, .name = current_.lexeme, .span = current_.span};

  if (!Expect(TokenType::kIdentifier, "expected enum name", diagnostics) ||
      !Expect(
          TokenType::kColon, "expected ':' before enum storage type",
          diagnostics)) {
    return false;
  }

  declaration.underlying = current_.lexeme;

  if (!Expect(
          TokenType::kIdentifier, "expected enum storage type", diagnostics) ||
      !Expect(
          TokenType::kLeftBrace, "expected '{' after enum type", diagnostics)) {
    return false;
  }

  while (!Match(TokenType::kRightBrace)) {
    EnumMemberDeclaration member{};
    if (!ParseEnumMember(is_flags, member, diagnostics)) return false;
    if (mode_ == Mode::kFull) declaration.members.push_back(std::move(member));
  }

  unit.enums.push_back(std::move(declaration));
  return true;
}

bool Parser::ParseEnumMember(
    bool is_flags, EnumMemberDeclaration& member,
    std::vector<Diagnostic>& diagnostics) {
  if (Match(TokenType::kAt)) {
    if (current_.lexeme == spelling::kAlias) {
      if (!ParseAlias(member.alias, diagnostics)) return false;
    } else if (current_.lexeme == spelling::kReserved) {
      member.is_reserved = true;
      Advance();
    } else {
      return Error("expected @alias or @reserved on enum member", diagnostics);
    }
  }

  member.span = current_.span;
  member.name = current_.lexeme;
  if (!Expect(TokenType::kIdentifier, "expected enum member", diagnostics) ||
      !Expect(TokenType::kEqual, "expected explicit enum value", diagnostics)) {
    return false;
  }

  if (is_flags && Check(TokenType::kIdentifier)) {
    do {
      if (!Check(TokenType::kIdentifier)) {
        return Error("expected a flag name", diagnostics);
      }

      if (mode_ == Mode::kFull) member.flags.push_back(current_.lexeme);

      Advance();
    } while (Match(TokenType::kPipe));
  } else {
    member.value = current_.lexeme;
    if (!Expect(
            TokenType::kNumber, "expected integer enum value", diagnostics)) {
      return false;
    }
  }

  return Expect(
      TokenType::kSemicolon, "expected ';' after enum member", diagnostics);
}

bool Parser::ParseMetadata(
    Metadata& metadata, std::vector<Diagnostic>& diagnostics) {
  if (current_.lexeme != spelling::kMeta) {
    return Error("expected @meta on a structure", diagnostics);
  }

  Advance();
  std::string key{};
  std::string value{};

  if (!Expect(TokenType::kLeftParen, "expected '(' after @meta", diagnostics) ||
      !ParseString(key, diagnostics)) {
    return false;
  }

  if (!Metadata::IsValidKey(key)) {
    return Error("invalid metadata key", diagnostics);
  }

  if (Match(TokenType::kComma) && !ParseString(value, diagnostics)) {
    return false;
  }

  if (value.find('\0') != std::string::npos) {
    return Error("metadata cannot contain a null character", diagnostics);
  }

  if (!Expect(
          TokenType::kRightParen, "expected ')' after metadata", diagnostics)) {
    return false;
  }

  if (!metadata.entries.emplace(std::move(key), std::move(value)).second) {
    return Error("duplicate metadata key", diagnostics);
  }

  return true;
}

bool Parser::ParseStructure(
    Metadata metadata, CompilationUnit& unit,
    std::vector<Diagnostic>& diagnostics) {
  StructureDeclaration structure{.metadata = std::move(metadata)};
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

  FinishSpan(structure.span);
  unit.structures.push_back(std::move(structure));

  return true;
}

bool Parser::ParseTypeArgument(
    TypeExpression& argument, std::vector<Diagnostic>& diagnostics) {
  // A literal such as the 4 in Fixed<u8, 4> is a value, not an element type.
  if (Check(TokenType::kNumber)) {
    argument.name = current_.lexeme;
    argument.span = current_.span;
    argument.is_value = true;
    Advance();
    return true;
  }

  if (Check(TokenType::kAt)) {
    if (!ParseAnnotations(argument, nullptr, diagnostics)) return false;
    if (Check(TokenType::kNumber)) {
      return Error(
          "constraints cannot annotate an integer argument", diagnostics);
    }
  }

  return ParseTypeExpression(argument, diagnostics);
}

bool Parser::ParseTypeExpression(
    TypeExpression& type, std::vector<Diagnostic>& diagnostics) {
  if (!Check(TokenType::kIdentifier)) {
    return Error("expected type identifier", diagnostics);
  }

  type.name = current_.lexeme;
  type.span.start = current_.span.start;
  Advance();

  if (Match(TokenType::kLeftAngle)) {
    do {
      TypeExpression argument{};
      if (!ParseTypeArgument(argument, diagnostics)) return false;

      if (mode_ == Mode::kFull) {
        type.arguments.push_back(std::move(argument));
      }
    } while (Match(TokenType::kComma));

    if (!Expect(TokenType::kRightAngle, "expected '>'", diagnostics)) {
      return false;
    }
  }

  FinishSpan(type.span);
  return true;
}

bool Parser::ParseString(
    std::string& value, std::vector<Diagnostic>& diagnostics) {
  if (!Check(TokenType::kString)) {
    return Error("expected a quoted string", diagnostics);
  }

  if (!DecodeStringLiteral(current_.lexeme, value)) {
    return Error("invalid UTF-8 string or escape", diagnostics);
  }

  Advance();
  return true;
}

bool Parser::ParseAuthoring(
    PropertyAuthoring& authoring, std::vector<Diagnostic>& diagnostics) {
  if (current_.lexeme == spelling::kRequired) {
    if (authoring.is_required) return Error("duplicate @required", diagnostics);

    authoring.is_required = true;

    Advance();
    if (Check(TokenType::kLeftParen)) {
      return Error("@required takes no arguments", diagnostics);
    }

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
      !ParseString(alias, diagnostics)) {
    return false;
  }

  if (!PropertyAuthoring::IsValidAlias(alias)) {
    return Error("expected an identifier as @alias", diagnostics);
  }

  return Expect(
      TokenType::kRightParen, "expected ')' after alias", diagnostics);
}

bool Parser::ParseMessage(
    ConstraintMessage& message, std::vector<Diagnostic>& diagnostics) {
  if (!Expect(
          TokenType::kLeftParen, "expected '(' after @message", diagnostics)) {
    return false;
  }

  if (!ParseString(message.text, diagnostics)) return false;

  if (Match(TokenType::kComma)) {
    if (!ParseString(message.key, diagnostics)) return false;
    if (message.key.empty()) return Error("empty message key", diagnostics);
  }

  if (!message.IsValid()) {
    return Error("invalid or oversized validation message or key", diagnostics);
  }

  return Expect(
      TokenType::kRightParen, "expected ')' after message", diagnostics);
}

bool Parser::ParseAnnotationArgument(
    ConstraintAnnotation& annotation, std::vector<Diagnostic>& diagnostics) {
  if (!Check(TokenType::kNumber) && !Check(TokenType::kIdentifier)) {
    return Error("expected number or property name", diagnostics);
  }

  if (mode_ == Mode::kFull) annotation.arguments.push_back(current_.lexeme);
  Advance();
  return true;
}

bool Parser::ParseComparison(
    ConditionExpression& condition, std::vector<Diagnostic>& diagnostics) {
  if (!Expect(
          TokenType::kIdentifier, "expected a property in @when",
          diagnostics)) {
    return false;
  }

  condition.property = previous_.lexeme;
  condition.negated = Match(TokenType::kNotEqual);
  if (!condition.negated && !Match(TokenType::kEqualEqual)) {
    // A bare property means "property == true". Type checking rejects
    // this shorthand for anything other than a Boolean.
    condition.value = spelling::kTrue;
    return true;
  }

  if (!IsLiteral(current_.type) && !Check(TokenType::kIdentifier)) {
    return Error("expected a literal or enum member in @when", diagnostics);
  }
  const auto operand{current_};
  Advance();

  if (operand.type == TokenType::kIdentifier && Match(TokenType::kDot)) {
    condition.qualifier = operand.lexeme;
    if (!Expect(
            TokenType::kIdentifier, "expected an enum member", diagnostics)) {
      return false;
    }
  }

  condition.value = previous_.lexeme;
  return true;
}

bool Parser::ParsePredicate(
    ConditionExpression& condition, std::size_t depth,
    std::vector<Diagnostic>& diagnostics) {
  const auto start{current_.span.start};
  bool negate{false};
  while (Match(TokenType::kBang)) negate = !negate;

  if (Match(TokenType::kLeftParen)) {
    if (depth >= kMaxConditionDepth) {
      return Error("@when nesting limit exceeded", diagnostics);
    }

    if (!ParseCondition(
            condition, ConditionKind::Any, depth + 1, diagnostics) ||
        !Expect(
            TokenType::kRightParen, "expected ')' after group", diagnostics)) {
      return false;
    }
  } else if (!ParseComparison(condition, diagnostics)) {
    return false;
  }

  if (negate) condition.negated = !condition.negated;
  condition.span.start = start;
  FinishSpan(condition.span);
  return true;
}

bool Parser::ParseCondition(
    ConditionExpression& condition, ConditionKind level, std::size_t depth,
    std::vector<Diagnostic>& diagnostics) {
  // A disjunction contains conjunctions, which in turn contain predicates.
  // Parentheses restart parsing at the outermost precedence level.
  const bool all{level == ConditionKind::All};
  const auto separator{all ? TokenType::kAndAnd : TokenType::kOrOr};
  const auto parse_operand{[&](ConditionExpression& operand) {
    if (all) return ParsePredicate(operand, depth, diagnostics);
    return ParseCondition(operand, ConditionKind::All, depth, diagnostics);
  }};

  if (!parse_operand(condition)) return false;
  if (!Check(separator)) return true;

  ConditionExpression group{.kind = level};
  group.span.start = condition.span.start;
  if (mode_ == Mode::kFull) group.operands.push_back(std::move(condition));
  while (Match(separator)) {
    ConditionExpression operand{};
    if (!parse_operand(operand)) return false;
    if (mode_ == Mode::kFull) group.operands.push_back(std::move(operand));
  }

  FinishSpan(group.span);
  condition = std::move(group);
  return true;
}

bool Parser::ParseWhen(
    std::vector<GuardedAnnotations>& groups, std::size_t depth,
    ConstraintAnnotation& skipped, ConstraintAnnotation*& previous,
    std::vector<Diagnostic>& diagnostics) {
  if (depth >= kMaxConditionDepth) {
    return Error("@when nesting limit exceeded", diagnostics);
  }

  GuardedAnnotations scratch{};
  auto& group{mode_ == Mode::kFull ? groups.emplace_back() : scratch};
  auto& condition{group.condition};
  const auto start{previous_.span.start};
  Advance();
  if (!Expect(TokenType::kLeftParen, "expected '(' after @when", diagnostics) ||
      !ParseCondition(condition, ConditionKind::Any, depth, diagnostics) ||
      !Expect(
          TokenType::kRightParen, "expected ')' after condition",
          diagnostics)) {
    return false;
  }

  condition.span.start = start;
  FinishSpan(condition.span);

  // A short rule can take a following @message in the enclosing scope.
  // A block handles its own messages and closes that scope at '}'.
  if (Match(TokenType::kLeftBrace)) {
    previous = nullptr;
    return ParseWhenBlock(group, depth, diagnostics);
  }

  if (!Expect(
          TokenType::kAt, "expected a constraint or '{' after @when",
          diagnostics)) {
    return false;
  }
  previous =
      mode_ == Mode::kFull ? &group.constraints.emplace_back() : &skipped;
  return ParseGuardedConstraint(*previous, diagnostics);
}

bool Parser::ParseAttachedMessage(
    ConstraintAnnotation* previous, std::vector<Diagnostic>& diagnostics) {
  if (!previous) {
    return Error("@message must immediately follow a constraint", diagnostics);
  }

  Advance();
  return ParseMessage(previous->message, diagnostics);
}

bool Parser::ParseGuardedConstraint(
    ConstraintAnnotation& rule, std::vector<Diagnostic>& diagnostics) {
  const auto name{current_.lexeme};
  if (name == spelling::kWhen) {
    return Error("use braces around a nested @when", diagnostics);
  }
  if (name == spelling::kMeta || name == spelling::kAlias) {
    return Error("@meta and @alias must be unconditional", diagnostics);
  }
  if (name == spelling::kMessage) {
    return Error("expected a validation rule after @when", diagnostics);
  }
  return ParseConstraint(rule, diagnostics);
}

bool Parser::ParseWhenBlock(
    GuardedAnnotations& group, std::size_t depth,
    std::vector<Diagnostic>& diagnostics) {
  if (Check(TokenType::kRightBrace)) {
    return Error(
        "expected at least one constraint in @when block", diagnostics);
  }

  // A message can only attach to a rule within these braces.
  ConstraintAnnotation skipped{};
  ConstraintAnnotation* previous{nullptr};
  while (!Match(TokenType::kRightBrace)) {
    if (!Expect(
            TokenType::kAt, "expected a constraint or '}' in @when block",
            diagnostics)) {
      return false;
    }

    if (current_.lexeme == spelling::kWhen) {
      if (!ParseWhen(group.nested, depth + 1, skipped, previous, diagnostics)) {
        return false;
      }
      continue;
    }

    if (current_.lexeme == spelling::kMessage) {
      if (!ParseAttachedMessage(previous, diagnostics)) return false;
      previous = nullptr;
      continue;
    }

    previous =
        mode_ == Mode::kFull ? &group.constraints.emplace_back() : &skipped;
    if (!ParseGuardedConstraint(*previous, diagnostics)) return false;
  }
  return true;
}

bool Parser::ParseConstraint(
    ConstraintAnnotation& annotation, std::vector<Diagnostic>& diagnostics) {
  annotation.span.start = previous_.span.start;
  annotation.name = current_.lexeme;
  if (!Expect(
          TokenType::kIdentifier, "expected annotation name after '@'",
          diagnostics)) {
    return false;
  }

  if (Match(TokenType::kLeftParen)) {
    do {
      if (!ParseAnnotationArgument(annotation, diagnostics)) return false;
    } while (Match(TokenType::kComma));

    if (!Expect(TokenType::kRightParen, "expected ')'", diagnostics))
      return false;
  }

  FinishSpan(annotation.span);

  return true;
}

bool Parser::ParseAnnotations(
    TypeExpression& type, PropertyDeclaration* property,
    std::vector<Diagnostic>& diagnostics) {
  // The declaration index checks adjacency without retaining annotations.
  ConstraintAnnotation skipped{};
  ConstraintAnnotation* previous{nullptr};
  while (Match(TokenType::kAt)) {
    const auto name{current_.lexeme};
    if (name == spelling::kMeta) {
      if (!property) return Error("@meta requires a declaration", diagnostics);
      if (!ParseMetadata(property->metadata, diagnostics)) return false;
    } else if (name == spelling::kAlias || name == spelling::kRequired) {
      if (!property) {
        return Error("@alias and @required require a property", diagnostics);
      }
      if (!ParseAuthoring(property->authoring, diagnostics)) return false;
    } else if (name == spelling::kMessage) {
      if (!ParseAttachedMessage(previous, diagnostics)) return false;
    } else if (name == spelling::kWhen) {
      if (!property) return Error("@when requires a property", diagnostics);

      if (!ParseWhen(property->guarded, 0, skipped, previous, diagnostics)) {
        return false;
      }
      continue;
    } else {
      const bool relation{FindRelation(name) != nullptr};
      if (relation && !property) {
        return Error("relationships require a property", diagnostics);
      }

      auto& rules{relation ? property->relations : type.constraints};
      previous = mode_ == Mode::kFull ? &rules.emplace_back() : &skipped;
      if (!ParseConstraint(*previous, diagnostics)) return false;
      continue;
    }

    previous = nullptr;
  }

  return true;
}

bool Parser::ParsePropertyDefault(
    PropertyDeclaration& property, std::vector<Diagnostic>& diagnostics) {
  if (!IsLiteral(current_.type) && !Check(TokenType::kIdentifier)) {
    return Error("expected default literal", diagnostics);
  }

  property.default_is_identifier = Check(TokenType::kIdentifier);
  property.default_value = current_.lexeme;
  property.default_span = current_.span;
  Advance();

  if (!property.default_is_identifier) return true;

  if (Match(TokenType::kDot)) {
    property.default_qualifier = property.default_value;
    property.default_value = current_.lexeme;
    return Expect(TokenType::kIdentifier, "expected enum member", diagnostics);
  }

  if (Match(TokenType::kLeftParen)) {
    return ParseConstructorArguments(property, diagnostics);
  }

  return true;
}

bool Parser::ParseProperty(
    PropertyDeclaration& property, std::vector<Diagnostic>& diagnostics) {
  if (!ParseAnnotations(property.type, &property, diagnostics)) return false;

  if (!Expect(
          TokenType::kProperty, "expected 'property' or '}'", diagnostics)) {
    return false;
  }

  property.span.start = previous_.span.start;

  if (!ParseTypeExpression(property.type, diagnostics)) return false;

  if (!Check(TokenType::kIdentifier)) {
    return Error("expected property name", diagnostics);
  }

  property.name = current_.lexeme;
  Advance();

  if (Match(TokenType::kEqual) &&
      !ParsePropertyDefault(property, diagnostics)) {
    return false;
  }

  if (!Expect(TokenType::kSemicolon, "expected ';'", diagnostics)) {
    return false;
  }

  FinishSpan(property.span);

  return true;
}
}  // namespace prism
