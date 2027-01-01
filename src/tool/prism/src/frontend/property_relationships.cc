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
#include <utility>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "literal.h"
#include "semantic_diagnostic.h"

namespace prism {
namespace semantic_detail {
namespace {
const Property* FindSibling(
    const Structure& record, const Property& field,
    const PropertyRelation& relation) {
  if (relation.other == field.name) return nullptr;

  const auto& fields{record.properties};
  const auto other{std::ranges::find(fields, relation.other, &Property::name)};
  return other == fields.end() ? nullptr : &*other;
}

bool ResolveEnumTrigger(
    const ConstraintAnnotation& annotation, const DeclaredType& type,
    PropertyRelation& relation, std::vector<Diagnostic>& diagnostics) {
  const auto* member{type.enumeration->FindMember(annotation.arguments[1])};
  if (!member || annotation.enum_qualifier != type.name) {
    return ReportError(
        diagnostics, annotation.span, "expected an enum member as condition");
  }

  relation.trigger = member->value;

  // A flag mask is stored as its underlying integer in generated records.
  if (!type.enumeration->is_flags) relation.enum_member = member->name;

  return true;
}

bool ResolveIntegerTrigger(
    const ConstraintAnnotation& annotation, PrimitiveType type,
    PropertyRelation& relation, std::vector<Diagnostic>& diagnostics) {
  if (!annotation.enum_qualifier.empty()) {
    return ReportError(
        diagnostics, annotation.span, "condition requires an integer");
  }

  DefaultValue trigger{};
  const auto literal{
      AnalyzeDefault(annotation.arguments[1], type, trigger)
          ? GetLiteral(trigger)
          : std::nullopt};

  if (!literal) {
    return ReportError(diagnostics, annotation.span, "invalid condition value");
  }

  relation.trigger = *literal;
  return true;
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

  if (declared) {
    return ResolveEnumTrigger(annotation, *declared, relation, diagnostics);
  }

  return ResolveIntegerTrigger(annotation, *target, relation, diagnostics);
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
    std::vector<Diagnostic>& diagnostics) {
  PropertyRelation relation{.kind = &kind, .message = annotation.message};
  if (annotation.arguments.size() != relation.ArgumentCount()) {
    return ReportError(
        diagnostics, annotation.span, "invalid property comparison arguments");
  }

  relation.other = annotation.arguments.front();
  const auto* other{FindSibling(record, field, relation)};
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

  if (!CheckDefaults(field, *other, relation, annotation.span, diagnostics)) {
    return false;
  }

  field.relations.push_back(std::move(relation));
  return true;
}
}  // namespace

bool AnalyzeRelationships(
    const StructureDeclaration& declaration, Structure& record,
    std::vector<Diagnostic>& diagnostics) {
  // All fields now exist, including references to later declarations.
  for (std::size_t i{0}; i < record.properties.size(); ++i) {
    for (const auto& annotation : declaration.properties[i].relations) {
      const auto* kind{FindRelation(annotation.name)};
      if (!kind) continue;

      if (!AnalyzeRelationship(
              annotation, *kind, record, record.properties[i], diagnostics)) {
        return false;
      }
    }
  }

  return true;
}
}  // namespace semantic_detail
}  // namespace prism
