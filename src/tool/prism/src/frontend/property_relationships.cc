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

#include "../semantic/condition_index.h"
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

// Keep qualified enum names for C++ emission.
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

bool CheckDefaults(
    const Property& field, const Property& other,
    const PropertyRelation& relation, SourceSpan span,
    std::vector<Diagnostic>& diagnostics) {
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
  if (annotation.arguments.size() != 1) {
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

  const auto* source{std::get_if<PrimitiveType>(&field.type.definition)};
  const auto* target{std::get_if<PrimitiveType>(&other->type.definition)};
  if (!source || !target || !PropertyRelation::AcceptsTypes(*source, *target)) {
    return ReportError(
        diagnostics, annotation.span, "incompatible property comparison types");
  }

  if (const auto* error{relation.FindConflict(field.relations)}) {
    return ReportError(diagnostics, annotation.span, error);
  }
  if (group) {
    if (const auto* error{relation.FindConflict(group->relations)}) {
      return ReportError(diagnostics, annotation.span, error);
    }
  }

  if (check_defaults &&
      !CheckDefaults(field, *other, relation, annotation.span, diagnostics)) {
    return false;
  }

  auto& destination{group ? group->relations : field.relations};
  destination.push_back(std::move(relation));
  return true;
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
  if (!ResolveConditionValue(
          expression, other->type.definition, condition.value,
          condition.enum_member, diagnostics)) {
    return false;
  }
  condition.NormalizeBooleanComparison();
  return true;
}

bool AnalyzeGuardedRule(
    const ConstraintAnnotation& rule, const Structure& record, Property& field,
    ConditionalRules& group, bool active,
    std::vector<Diagnostic>& diagnostics) {
  if (rule.name == spelling::kRequired) {
    if (!rule.arguments.empty()) {
      return ReportError(
          diagnostics, rule.span, "@required takes no arguments");
    }
    if (field.authoring.is_required || group.required) {
      return ReportError(diagnostics, rule.span, "duplicate @required");
    }

    group.required = rule.message;
    return true;
  }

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

// A nested guard is an ordered conjunction. Flatten unnegated AND chains
// so a nested rule and its equivalent flat spelling use the same group.
// A disjunction or a negated group must remain a single operand.
PropertyCondition CombineConditions(
    const PropertyCondition& parent, PropertyCondition child) {
  PropertyCondition result{.kind = ConditionKind::All};
  if (parent.kind == ConditionKind::All && !parent.negated) {
    result.operands = parent.operands;
  } else {
    result.operands.push_back(parent);
  }

  if (child.kind == ConditionKind::All && !child.negated) {
    for (auto& operand : child.operands) {
      result.operands.push_back(std::move(operand));
    }
  } else {
    result.operands.push_back(std::move(child));
  }
  return result;
}

bool AnalyzeGuardedConstraints(
    const GuardedAnnotations& guarded, PropertyCondition condition,
    const Structure& record, Property& field, ConditionIndex& groups,
    std::vector<Diagnostic>& diagnostics) {
  auto& group{groups.FindOrAdd(std::move(condition)).first};
  // Resolve the guard once per block. Inactive rules still need type and
  // conflict checks, but they do not constrain the default value.
  const auto lookup{[&](std::string_view name) {
    return GetLiteral(FindSibling(record, field, name)->default_value);
  }};
  const bool active{group.condition.Evaluate(lookup).value_or(false)};
  for (const auto& rule : guarded.constraints) {
    if (!AnalyzeGuardedRule(rule, record, field, group, active, diagnostics)) {
      return false;
    }
  }
  return true;
}

bool AnalyzeGuardedGroup(
    const GuardedAnnotations& guarded, const Structure& record, Property& field,
    ConditionIndex& groups, std::vector<Diagnostic>& diagnostics,
    const PropertyCondition* parent = nullptr) {
  PropertyCondition condition{};
  if (!ResolveCondition(
          guarded.condition, record, field, condition, diagnostics)) {
    return false;
  }
  if (parent) condition = CombineConditions(*parent, std::move(condition));

  // Emit each group at its first rule. A block containing only nested
  // guards contributes its condition but has no rules of its own.
  bool pending{!guarded.constraints.empty()};
  for (const auto& nested : guarded.nested) {
    if (pending && guarded.constraints.front().span.start.offset <
                       nested.condition.span.start.offset) {
      if (!AnalyzeGuardedConstraints(
              guarded, condition, record, field, groups, diagnostics)) {
        return false;
      }
      pending = false;
    }

    if (!AnalyzeGuardedGroup(
            nested, record, field, groups, diagnostics, &condition)) {
      return false;
    }
  }

  return !pending ||
         AnalyzeGuardedConstraints(
             guarded, std::move(condition), record, field, groups, diagnostics);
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

    const auto& guarded{declaration.properties[i].guarded};
    if (guarded.empty()) continue;

    ConditionIndex groups{field.conditional};
    for (const auto& group : guarded) {
      if (!AnalyzeGuardedGroup(group, record, field, groups, diagnostics)) {
        return false;
      }
    }
  }

  return true;
}
}  // namespace semantic_detail
}  // namespace prism
