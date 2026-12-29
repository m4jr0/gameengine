// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "semantic_detail.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <type_traits>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
namespace semantic_detail {
namespace {
template <typename T>
bool ReadBound(const PropertyAnnotation& annotation, std::size_t index,
               PrimitiveType type, std::optional<T>& bound,
               std::vector<Diagnostic>& diagnostics) {
  if (bound) {
    return ReportError(diagnostics, annotation.span,
                       "duplicate validation bound");
  }

  // Resolve angle bounds at the field's precision. Both generators receive
  // the same numeric bound, with no dependency on an engine math header.
  const auto spelling{annotation.arguments[index]};
  if constexpr (std::is_floating_point_v<T>) {
    if (spelling == "half_pi") {
      bound = std::numbers::pi_v<T> / 2;
      return true;
    }
  }

  DefaultValue literal{};
  if (!AnalyzeDefault(spelling, type, literal) ||
      !std::holds_alternative<T>(literal)) {
    return ReportError(diagnostics, annotation.span,
                       "invalid or out-of-range validation bound");
  }

  bound = std::get<T>(literal);
  return true;
}

template <typename T>
bool AnalyzeNumericConstraints(const PropertyDeclaration& field,
                               PrimitiveType type, Property& property,
                               std::vector<Diagnostic>& diagnostics) {
  auto& bounds{property.constraints.emplace<NumericConstraints<T>>()};
  for (const auto& annotation : field.annotations) {
    const auto name{annotation.name};
    if (FindRelation(name))
      continue;  // Resolved after all properties are known.
    if (name == "finite") {
      if (!IsFloatingPoint(type) || !annotation.arguments.empty()) {
        return ReportError(diagnostics, annotation.span,
                           "@finite requires a float and no arguments");
      }
      if (bounds.finite) {
        return ReportError(diagnostics, annotation.span, "duplicate @finite");
      }

      bounds.finite = true;
      bounds.finite_message = annotation.message;
      continue;
    }

    if (name == "positive" || name == "negative") {
      const bool positive{name == "positive"};
      auto& bound{positive ? bounds.minimum : bounds.maximum};
      if (bound || !annotation.arguments.empty())
        return ReportError(
            diagnostics, annotation.span,
            "duplicate bound or unexpected sign constraint arguments");
      bound = T{0};
      (positive ? bounds.minimum_message : bounds.maximum_message) =
          annotation.message;
      (positive ? bounds.exclusive_min : bounds.exclusive_max) = true;
      continue;
    }

    const bool range{name == "range"};
    const bool lower{name == "min" || name == "exclusive_min"};
    const bool upper{name == "max" || name == "exclusive_max"};
    if (!range && !lower && !upper) {
      return ReportError(
          diagnostics, annotation.span,
          "expected @finite, @positive, @negative, @min, @max, @exclusive_min, "
          "@exclusive_max or "
          "@range");
    }
    if (annotation.arguments.size() != (range ? 2u : 1u)) {
      return ReportError(
          diagnostics, annotation.span, "expected one bound or two for @range");
    }

    if ((range || lower) &&
        !ReadBound(annotation, 0, type, bounds.minimum, diagnostics)) {
      return false;
    }
    if ((range || upper) &&
        !ReadBound(
            annotation, range ? 1 : 0, type, bounds.maximum, diagnostics)) {
      return false;
    }
    if (range || lower) bounds.minimum_message = annotation.message;
    if (range || upper) bounds.maximum_message = annotation.message;
    if (lower) bounds.exclusive_min = name == "exclusive_min";
    if (upper) bounds.exclusive_max = name == "exclusive_max";
  }
  if (!bounds.IsSatisfiable(type)) {
    return ReportError(
        diagnostics, field.annotations.back().span,
        "validation bounds admit no representable value");
  }

  // Constants are resolved by native bindings. Only literal defaults are
  // available for checking during semantic analysis.
  if (const auto* value{std::get_if<T>(&property.default_value)}) {
    if (!bounds.AcceptsMinimum(*value) || !bounds.AcceptsMaximum(*value)) {
      return ReportError(diagnostics, field.default_span,
                         "default value violates validation bounds");
    }
  }

  return true;
}

bool AnalyzeLengthConstraints(const PropertyDeclaration& field,
                              Property& property,
                              std::vector<Diagnostic>& diagnostics) {
  auto& length{property.constraints.emplace<LengthConstraints>()};
  for (const auto& annotation : field.annotations) {
    if (FindRelation(annotation.name)) continue;
    if (annotation.name == "nonempty") {
      if (length.nonempty || !annotation.arguments.empty()) {
        return ReportError(diagnostics, annotation.span,
                           "duplicate @nonempty or unexpected arguments");
      }
      length.nonempty = true;
      length.nonempty_message = annotation.message;
    } else if (annotation.name == "max_length") {
      if (annotation.arguments.size() != 1) {
        return ReportError(diagnostics, annotation.span,
                           "@max_length requires one unsigned integer");
      }
      length.max_length_message = annotation.message;
      if (!ReadBound(annotation, 0, PrimitiveType::kU64, length.max_length,
                     diagnostics)) {
        return false;
      }
    } else {
      return ReportError(diagnostics, annotation.span,
                         "expected @nonempty or @max_length");
    }

    if (length.nonempty && length.max_length == 0) {
      return ReportError(diagnostics, annotation.span,
                         "@nonempty conflicts with @max_length(0)");
    }
  }

  return true;
}
}  // namespace

bool AnalyzeConstraints(const PropertyDeclaration& field, Property& property,
                        std::vector<Diagnostic>& diagnostics) {
  // Relationships are resolved once all sibling properties are known.
  if (std::all_of(
          field.annotations.begin(), field.annotations.end(),
          [](const auto& entry) { return FindRelation(entry.name); }))
    return true;

  const auto* scalar{std::get_if<PrimitiveType>(&property.type)};
  if (const auto* declared{std::get_if<DeclaredType>(&property.type)}) {
    if (declared->is_sized)
      return AnalyzeLengthConstraints(field, property, diagnostics);
    if (declared->components) scalar = &declared->components->type;
  }
  if (scalar) {
    const auto type{*scalar};
    if (IsSignedInteger(type)) {
      return AnalyzeNumericConstraints<std::int64_t>(field, type, property,
                                                     diagnostics);
    }
    if (IsUnsignedInteger(type)) {
      return AnalyzeNumericConstraints<std::uint64_t>(field, type, property,
                                                      diagnostics);
    }
    if (type == PrimitiveType::kF32) {
      return AnalyzeNumericConstraints<float>(
          field, type, property, diagnostics);
    }
    if (type == PrimitiveType::kF64) {
      return AnalyzeNumericConstraints<double>(
          field, type, property, diagnostics);
    }
  }

  return ReportError(
      diagnostics, field.annotations.front().span,
      "validation requires a numeric, @components or @sized type");
}

namespace {
std::optional<PrimitiveValue> Literal(const DefaultValue& value) {
  return std::visit(
      [](const auto& item) -> std::optional<PrimitiveValue> {
        if constexpr (std::is_constructible_v<PrimitiveValue, decltype(item)>)
          return PrimitiveValue{item};
        return {};
      },
      value);
}
}  // namespace

bool AnalyzeRelationships(
    const StructureDeclaration& declaration, Structure& record,
    std::vector<Diagnostic>& diagnostics) {
  for (std::size_t i{0}; i < record.properties.size(); ++i) {
    auto& field{record.properties[i]};
    for (const auto& annotation : declaration.properties[i].annotations) {
      const auto* kind{FindRelation(annotation.name)};
      if (!kind) continue;
      PropertyRelation relation{.kind = kind, .message = annotation.message};
      if (annotation.arguments.size() != (relation.IsConditional() ? 2u : 1u))
        return ReportError(
            diagnostics, annotation.span,
            "invalid property comparison arguments");
      relation.other = annotation.arguments[0];
      const auto& fields{record.properties};
      const auto other{std::find_if(
          fields.begin(), fields.end(), [&](const Property& candidate) {
            return candidate.name == relation.other;
          })};
      if (other == fields.end() || field.name == relation.other)
        return ReportError(
            diagnostics, annotation.span,
            "expected another property in this record");
      const auto* source{std::get_if<PrimitiveType>(&field.type)};
      const auto* target{std::get_if<PrimitiveType>(&other->type)};
      const auto* declared{std::get_if<DeclaredType>(&other->type)};
      if (relation.IsConditional() && declared && declared->enumeration)
        target = &declared->enumeration->underlying;
      const auto* owner{std::get_if<DeclaredType>(&field.type)};
      if (!target ||
          !relation.AcceptsTypes(source, owner && owner->is_sized, *target))
        return ReportError(
            diagnostics, annotation.span,
            "incompatible property comparison types");
      if (declared && declared->enumeration) {
        const auto* member{
            declared->enumeration->FindMember(annotation.arguments[1])};
        if (!member || annotation.enum_qualifier != declared->name)
          return ReportError(
              diagnostics, annotation.span,
              "expected an enum member as condition");
        relation.trigger = member->value;
        relation.enum_member = member->name;
      } else if (relation.IsConditional()) {
        if (!annotation.enum_qualifier.empty())
          return ReportError(
              diagnostics, annotation.span, "condition requires an integer");
        DefaultValue trigger{};
        if (!AnalyzeDefault(annotation.arguments[1], *target, trigger))
          return ReportError(
              diagnostics, annotation.span, "invalid condition value");
        relation.trigger = *Literal(trigger);
      }
      if (relation.ConflictsWith(
              field.constraints, field.authoring.is_required))
        return ReportError(
            diagnostics, annotation.span, "conflicting property constraint");
      for (const auto& prior : field.relations)
        if (relation.ConflictsWith(prior))
          return ReportError(
              diagnostics, annotation.span,
              "duplicate or conflicting property comparison");
      const auto value{Literal(field.default_value)};
      const auto reference{Literal(other->default_value)};
      if (!relation.ChecksPresence() &&
          value &&
          reference &&
          !relation.Accepts(*value, *reference))
        return ReportError(
            diagnostics, annotation.span,
            "defaults violate property comparison");
      field.relations.push_back(std::move(relation));
    }
  }
  return true;
}
}  // namespace semantic_detail
}  // namespace prism
