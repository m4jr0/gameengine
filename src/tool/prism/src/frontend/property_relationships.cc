// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "property_relationships.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "literal.h"
#include "property_constraints.h"
#include "semantic_diagnostic.h"
#include "spelling.h"

namespace prism {
namespace semantic_detail {
namespace {
const Property* FindSibling(
    const Structure& record, const Property& field, std::string_view name) {
  if (name == field.name) return nullptr;

  const auto& fields{record.properties};
  const auto other{std::ranges::find(fields, name, &Property::name)};
  return other == fields.end() ? nullptr : &*other;
}

// Both @when and the original *_if rules compare a sibling against a
// literal of its declared type. Keep qualified enum names for C++ emission.
bool ResolveConditionValue(
    const ConditionExpression& expression, const Type& type,
    PrimitiveValue& value, std::string& enum_member,
    std::vector<Diagnostic>& diagnostics) {
  if (const auto* declared{std::get_if<DeclaredType>(&type)}) {
    if (!declared->enumeration) {
      return ReportError(
          diagnostics, expression.span,
          "condition requires a primitive or enum property");
    }

    const auto* member{declared->enumeration->FindMember(expression.value)};
    if (!member || expression.qualifier != declared->name) {
      return ReportError(
          diagnostics, expression.span, "expected an enum member as condition");
    }

    value = member->value;
    // A flag mask is stored as its underlying integer in generated records.
    if (!declared->enumeration->is_flags) enum_member = member->name;
    return true;
  }

  DefaultValue trigger{};
  if (expression.qualifier.empty() &&
      AnalyzeDefault(
          expression.value, std::get<PrimitiveType>(type), trigger)) {
    if (const auto literal{GetLiteral(trigger)}) {
      value = *literal;
      return true;
    }
  }

  return ReportError(diagnostics, expression.span, "invalid condition value");
}

bool ResolveOperands(
    const ConstraintAnnotation& annotation, const Property& field,
    const Property& other, PropertyRelation& relation,
    std::vector<Diagnostic>& diagnostics) {
  const auto* source{std::get_if<PrimitiveType>(&field.type.definition)};
  const auto* owner{std::get_if<DeclaredType>(&field.type.definition)};
  const auto* target{std::get_if<PrimitiveType>(&other.type.definition)};
  const auto* declared{std::get_if<DeclaredType>(&other.type.definition)};

  // Conditional rules may test an enum member using its underlying integer.
  // Ordinary comparisons require two properties of the same primitive type.
  if (relation.IsConditional() && declared && declared->enumeration) {
    target = &declared->enumeration->underlying;
  }

  if (!target ||
      !relation.AcceptsTypes(source, owner && owner->is_sized, *target)) {
    return ReportError(
        diagnostics, annotation.span, "incompatible property comparison types");
  }

  if (!relation.IsConditional()) return true;

  if (relation.ChecksEquality()) {
    DefaultValue value{};

    const auto expected{
        AnalyzeDefault(annotation.arguments[2], *source, value)
            ? GetLiteral(value)
            : std::nullopt};

    if (!expected) {
      return ReportError(
          diagnostics, annotation.span,
          "expected a numeric literal of the property type");
    }

    relation.expected = *expected;
  }

  return ResolveConditionValue(
      {.qualifier = annotation.enum_qualifier,
       .value = annotation.arguments[1],
       .span = annotation.span},
      other.type.definition, relation.trigger, relation.enum_member,
      diagnostics);
}

bool CheckConflicts(
    const Property& field, const PropertyRelation& relation, SourceSpan span,
    std::vector<Diagnostic>& diagnostics) {
  if (relation.ConflictsWith(
          field.type.constraints, field.authoring.is_required,
          std::get_if<PrimitiveType>(&field.type.definition))) {
    return ReportError(diagnostics, span, "conflicting property constraint");
  }

  for (const auto& prior : field.relations) {
    if (relation.ConflictsWith(prior)) {
      return ReportError(
          diagnostics, span, "duplicate or conflicting property comparison");
    }
  }

  return true;
}

bool CheckDefaults(
    const Property& field, const Property& other,
    const PropertyRelation& relation, SourceSpan span,
    std::vector<Diagnostic>& diagnostics) {
  // A default says nothing about whether an author supplied the property.
  if (relation.ChecksPresence()) return true;

  const auto value{GetLiteral(field.default_value)};
  const auto reference{GetLiteral(other.default_value)};
  if (value && reference && !relation.Accepts(*value, *reference)) {
    return ReportError(
        diagnostics, span, "defaults violate property comparison");
  }

  return true;
}

bool AnalyzeRelationship(
    const ConstraintAnnotation& annotation, const RelationKind& kind,
    const Structure& record, Property& field,
    std::vector<Diagnostic>& diagnostics, ConditionalRules* group = nullptr,
    bool check_defaults = true) {
  PropertyRelation relation{.kind = &kind, .message = annotation.message};
  if (annotation.arguments.size() != relation.ArgumentCount()) {
    return ReportError(
        diagnostics, annotation.span, "invalid property comparison arguments");
  }

  relation.other = annotation.arguments.front();
  const auto* other{FindSibling(record, field, relation.other)};
  if (!other) {
    return ReportError(
        diagnostics, annotation.span,
        "expected another property in this record");
  }

  if (!ResolveOperands(annotation, field, *other, relation, diagnostics)) {
    return false;
  }

  if (!CheckConflicts(field, relation, annotation.span, diagnostics)) {
    return false;
  }

  if (check_defaults &&
      !CheckDefaults(field, *other, relation, annotation.span, diagnostics)) {
    return false;
  }

  if (group) {
    for (const auto& prior : group->relations) {
      if (relation.ConflictsWith(prior)) {
        return ReportError(
            diagnostics, annotation.span, "duplicate guarded comparison");
      }
    }
  }

  auto& destination{group ? group->relations : field.relations};
  destination.push_back(std::move(relation));
  return true;
}

ConditionalRules& GetConditionalRules(
    Property& field, PropertyCondition condition) {
  auto& groups{field.conditional};
  const auto found{
      std::ranges::find(groups, condition, &ConditionalRules::condition)};
  if (found != groups.end()) return *found;

  auto& group{groups.emplace_back()};
  group.condition = std::move(condition);
  return group;
}

bool ResolveCondition(
    const ConditionExpression& expression, const Structure& record,
    const Property& field, PropertyCondition& condition,
    std::vector<Diagnostic>& diagnostics) {
  condition.kind = expression.kind;
  condition.negated = expression.negated;
  if (expression.kind != ConditionKind::Comparison) {
    // Resolve every operand before evaluating defaults. Even a branch that
    // short-circuits for the default record must be well typed.
    condition.operands.reserve(expression.operands.size());
    for (const auto& operand : expression.operands) {
      if (!ResolveCondition(
              operand, record, field, condition.operands.emplace_back(),
              diagnostics)) {
        return false;
      }
    }
    return true;
  }

  const auto* other{FindSibling(record, field, expression.property)};
  if (!other) {
    return ReportError(
        diagnostics, expression.span,
        "expected another property in this record");
  }

  condition.property = expression.property;
  return ResolveConditionValue(
      expression, other->type.definition, condition.value,
      condition.enum_member, diagnostics);
}

bool AnalyzeGuardedRule(
    const GuardedAnnotation& guarded, const Structure& record, Property& field,
    std::vector<Diagnostic>& diagnostics) {
  PropertyCondition condition{};
  if (!ResolveCondition(
          guarded.condition, record, field, condition, diagnostics)) {
    return false;
  }

  auto& group{GetConditionalRules(field, std::move(condition))};
  const auto& rule{guarded.constraint};
  if (rule.name == spelling::kRequired) {
    if (field.authoring.is_required ||
        group.required ||
        !rule.arguments.empty()) {
      return ReportError(
          diagnostics, rule.span,
          "duplicate @required or unexpected arguments");
    }

    group.required = rule.message;
    return true;
  }

  // Check literal defaults only if the condition is known to hold. The
  // rule itself must still be well typed when the condition is false.
  const auto lookup{[&](std::string_view name) {
    return GetLiteral(FindSibling(record, field, name)->default_value);
  }};
  const bool active{group.condition.Evaluate(lookup).value_or(false)};
  if (const auto* kind{FindRelation(rule.name)}) {
    return AnalyzeRelationship(
        rule, *kind, record, field, diagnostics, &group, active);
  }

  if (!ApplyGuardedConstraint(
          rule, field.type, group.constraints, diagnostics)) {
    return false;
  }

  if (active && !AcceptsDefault(group.constraints, field.default_value)) {
    return ReportError(
        diagnostics, rule.span, "default value violates guarded constraint");
  }

  return true;
}
}  // namespace

bool AnalyzeRelationships(
    const StructureDeclaration& declaration, Structure& record,
    std::vector<Diagnostic>& diagnostics) {
  // All fields now exist, including references to later declarations.
  for (std::size_t i{0}; i < record.properties.size(); ++i) {
    auto& field{record.properties[i]};
    for (const auto& annotation : declaration.properties[i].relations) {
      const auto* kind{FindRelation(annotation.name)};
      if (!kind) continue;

      if (!AnalyzeRelationship(annotation, *kind, record, field, diagnostics)) {
        return false;
      }
    }

    for (const auto& guarded : declaration.properties[i].guarded) {
      if (!AnalyzeGuardedRule(guarded, record, field, diagnostics))
        return false;
    }
  }

  return true;
}
}  // namespace semantic_detail
}  // namespace prism
