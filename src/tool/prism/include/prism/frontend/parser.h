// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_PARSER_H_
#define PRISM_FRONTEND_PARSER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/ast.h"
#include "prism/frontend/diagnostic.h"
#include "prism/frontend/lexer.h"

namespace prism {
class Parser {
 public:
  explicit Parser(Lexer& lexer);

  bool ParseCompilationUnit(
      CompilationUnit& unit, std::vector<Diagnostic>& diagnostics);

  bool ParseDeclarationIndex(
      DeclarationIndex& index, std::vector<Diagnostic>& diagnostics);

 private:
  enum class Mode { kFull, kDeclarations };

  bool ParseUnit(CompilationUnit& unit, std::vector<Diagnostic>& diagnostics);

  void Advance();
  void FinishSpan(SourceSpan& span) const;

  [[nodiscard]] bool Check(TokenType type) const;
  bool Match(TokenType type);
  bool Expect(
      TokenType type, const char* message,
      std::vector<Diagnostic>& diagnostics);

  bool ParseQualifiedName(
      std::vector<std::string_view>& segments, const char* message,
      std::vector<Diagnostic>& diagnostics);
  bool ParseNamespace(
      CompilationUnit& unit, std::vector<Diagnostic>& diagnostics);
  bool ParseImports(
      CompilationUnit& unit, std::vector<Diagnostic>& diagnostics);
  bool ParseExternalConstant(
      CompilationUnit& unit, std::vector<Diagnostic>& diagnostics);
  bool ParseIdentifierList(
      std::vector<std::string_view>& parameters,
      std::vector<Diagnostic>& diagnostics);
  bool ParseConstructorArguments(
      PropertyDeclaration& property, std::vector<Diagnostic>& diagnostics);
  bool ParseGenericParameters(
      ExternalTypeDeclaration& declaration,
      std::vector<Diagnostic>& diagnostics);
  bool ParseDeclarations(
      CompilationUnit& unit, std::vector<Diagnostic>& diagnostics);
  bool ParseDeclaration(
      CompilationUnit& unit, std::vector<Diagnostic>& diagnostics);
  bool ParseAnnotatedStructure(
      CompilationUnit& unit, std::vector<Diagnostic>& diagnostics);
  bool ParseAnnotatedExternalType(
      CompilationUnit& unit, std::vector<Diagnostic>& diagnostics);
  bool ParseExternalType(
      ExternalTypeDeclaration declaration, CompilationUnit& unit,
      std::vector<Diagnostic>& diagnostics);
  bool ParseAlias(std::string& alias, std::vector<Diagnostic>& diagnostics);
  bool ParseEnum(
      CompilationUnit& unit, std::vector<Diagnostic>& diagnostics,
      bool is_flags = false);
  bool ParseEnumMember(
      bool is_flags, EnumMemberDeclaration& member,
      std::vector<Diagnostic>& diagnostics);
  bool ParseMetadata(Metadata& metadata, std::vector<Diagnostic>& diagnostics);
  bool ParseStructure(
      Metadata metadata, CompilationUnit& unit,
      std::vector<Diagnostic>& diagnostics);
  bool ParseTypeArgument(
      TypeExpression& argument, std::vector<Diagnostic>& diagnostics);
  bool ParseTypeExpression(
      TypeExpression& type, std::vector<Diagnostic>& diagnostics);
  bool ParseString(std::string& value, std::vector<Diagnostic>& diagnostics);
  bool ParseAuthoring(
      PropertyAuthoring& authoring, std::vector<Diagnostic>& diagnostics);
  bool ParseMessage(
      ConstraintMessage& message, std::vector<Diagnostic>& diagnostics);
  bool ParseAnnotationArgument(
      ConstraintAnnotation& annotation, std::vector<Diagnostic>& diagnostics);
  bool ParseComparison(
      ConditionExpression& condition, std::vector<Diagnostic>& diagnostics);
  bool ParsePredicate(
      ConditionExpression& condition, std::size_t depth,
      std::vector<Diagnostic>& diagnostics);
  bool ParseCondition(
      ConditionExpression& condition, ConditionKind level, std::size_t depth,
      std::vector<Diagnostic>& diagnostics);
  bool ParseWhen(
      std::vector<GuardedAnnotations>& groups, std::size_t depth,
      ConstraintAnnotation& skipped, ConstraintAnnotation*& previous,
      std::vector<Diagnostic>& diagnostics);
  bool ParseWhenBlock(
      GuardedAnnotations& group, std::size_t depth,
      std::vector<Diagnostic>& diagnostics);
  bool ParseGuardedConstraint(
      ConstraintAnnotation& rule, std::vector<Diagnostic>& diagnostics);
  bool ParseAttachedMessage(
      ConstraintAnnotation* previous, std::vector<Diagnostic>& diagnostics);
  bool ParseConstraint(
      ConstraintAnnotation& annotation, std::vector<Diagnostic>& diagnostics);
  bool ParseAnnotations(
      TypeExpression& type, PropertyDeclaration* property,
      std::vector<Diagnostic>& diagnostics);
  bool ParsePropertyDefault(
      PropertyDeclaration& property, std::vector<Diagnostic>& diagnostics);
  bool ParseProperty(
      PropertyDeclaration& property, std::vector<Diagnostic>& diagnostics);

  bool Error(const char* message, std::vector<Diagnostic>& diagnostics);

  Lexer& lexer_;
  Token current_{};
  Token previous_{};
  Mode mode_{Mode::kFull};
};
}  // namespace prism

#endif  // PRISM_FRONTEND_PARSER_H_
