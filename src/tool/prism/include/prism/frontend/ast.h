// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_AST_H_
#define PRISM_FRONTEND_AST_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <string_view>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/source_location.h"
#include "prism/semantic/condition.h"
#include "prism/semantic/constraint_message.h"
#include "prism/semantic/metadata.h"
#include "prism/semantic/property_authoring.h"

namespace prism {
struct ConstraintAnnotation {
  std::string_view name{};
  std::vector<std::string_view> arguments{};
  ConstraintMessage message{};
  SourceSpan span{};
};

struct ConditionExpression {
  ConditionKind kind{ConditionKind::Comparison};
  std::vector<ConditionExpression> operands{};
  std::string_view property{};
  std::string_view qualifier{};
  std::string_view value{};
  bool negated{false};
  SourceSpan span{};
};

// Both @when forms share one condition across all rules in the group.
struct GuardedAnnotations {
  ConditionExpression condition{};
  std::vector<ConstraintAnnotation> constraints{};
  std::vector<GuardedAnnotations> nested{};
};

struct TypeExpression {
  std::string_view name{};
  std::vector<TypeExpression> arguments{};
  std::vector<ConstraintAnnotation> constraints{};
  SourceSpan span{};
  bool is_value{false};
};

struct GenericParameterDeclaration {
  std::string_view name{};
  std::string_view value_type{};
  SourceSpan span{};
};

struct PropertyDeclaration {
  TypeExpression type{};

  std::string_view name{};
  std::string_view default_qualifier{};
  std::string_view default_value{};

  SourceSpan span{};
  SourceSpan default_span{};

  std::vector<std::string_view> constructor_arguments{};

  bool default_is_identifier{false};
  bool default_is_constructor{false};
  std::vector<ConstraintAnnotation> relations{};
  std::vector<GuardedAnnotations> guarded{};
  PropertyAuthoring authoring{};
  Metadata metadata{};
};

struct EnumMemberDeclaration {
  std::vector<std::string_view> flags{};
  std::string_view name{};
  std::string_view value{};
  std::string alias{};
  SourceSpan span{};
  bool is_reserved{false};
};

struct EnumDeclaration {
  bool is_flags{false};
  std::string_view name{};
  std::string_view underlying{};
  std::vector<EnumMemberDeclaration> members{};
  SourceSpan span{};
};

struct StructureDeclaration {
  Metadata metadata{};
  std::string_view name{};
  std::vector<PropertyDeclaration> properties{};
  SourceSpan span{};
};

struct ImportDeclaration {
  std::vector<std::string_view> segments{};
  SourceSpan span{};
};

struct ExternalConstantDeclaration {
  std::string_view type{};
  std::string_view name{};
  SourceSpan span{};
};

struct ExternalTypeDeclaration {
  std::string_view name{};
  SourceSpan span{};
  std::vector<std::vector<std::string_view>> constructors{};
  std::vector<GenericParameterDeclaration> type_parameters{};
  bool is_sized{false};
  std::vector<std::string_view> components{};
};

struct IndexedDeclaration {
  std::string_view name{};
  bool is_external{false};
};

struct DeclarationIndex {
  std::vector<std::string_view> namespace_segments{};
  std::vector<IndexedDeclaration> declarations{};
};

struct CompilationUnit {
  std::vector<ExternalConstantDeclaration> external_constants{};
  std::vector<ExternalTypeDeclaration> external_types{};
  std::vector<ImportDeclaration> imports{};
  std::vector<std::string_view> namespace_segments{};
  std::vector<EnumDeclaration> enums{};
  std::vector<StructureDeclaration> structures{};
};
}  // namespace prism

#endif  // PRISM_FRONTEND_AST_H_
