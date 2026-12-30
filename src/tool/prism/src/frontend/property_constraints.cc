// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "property_constraints.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "literal.h"
#include "numeric_constants.h"
#include "semantic_diagnostic.h"
#include "spelling.h"

namespace prism {
namespace semantic_detail {
namespace {
template <typename T>
std::optional<T> ParseBoundLiteral(std::string_view text, PrimitiveType type) {
  DefaultValue literal{};
  if (!AnalyzeDefault(text, type, literal)) return std::nullopt;
  if (const auto* value{std::get_if<T>(&literal)}) return *value;
  return std::nullopt;
}

template <typename T>
bool ReadBound(
    const PropertyAnnotation& annotation, std::size_t index, PrimitiveType type,
    std::optional<T>& bound, std::vector<Diagnostic>& diagnostics) {
  if (bound) {
    return ReportError(
        diagnostics, annotation.span, "duplicate validation bound");
  }

  const auto argument{annotation.arguments[index]};
  bound = FindBoundConstant<T>(argument);
  if (bound) {
    // The storage type may be wider than the declared type (e.g. u64 for u8).
    if constexpr (std::is_integral_v<T>) {
      const auto range{GetIntegerRange<T>(type)};
      if (*bound < range.lowest || *bound > range.highest) {
        return ReportError(
            diagnostics, annotation.span, "out-of-range validation constant");
      }
    }

    return true;
  }

  bound = ParseBoundLiteral<T>(argument, type);
  if (!bound) {
    return ReportError(
        diagnostics, annotation.span,
        "invalid or out-of-range validation bound");
  }

  return true;
}

template <typename T>
bool ApplyFinite(
    const PropertyAnnotation& annotation, NumericConstraints<T>& bounds,
    std::vector<Diagnostic>& diagnostics) {
  if (!std::is_floating_point_v<T> || !annotation.arguments.empty()) {
    return ReportError(
        diagnostics, annotation.span,
        "@finite requires a float and no arguments");
  }

  if (bounds.finite) {
    return ReportError(diagnostics, annotation.span, "duplicate @finite");
  }

  bounds.finite = true;
  bounds.finite_message = annotation.message;
  return true;
}

template <typename T>
bool ApplySign(
    const PropertyAnnotation& annotation, NumericConstraints<T>& bounds,
    std::vector<Diagnostic>& diagnostics) {
  // @positive and @negative are exclusive bounds at zero.
  const bool positive{annotation.name == spelling::kPositive};
  auto& bound{positive ? bounds.minimum : bounds.maximum};
  if (bound || !annotation.arguments.empty()) {
    return ReportError(
        diagnostics, annotation.span,
        "duplicate bound or unexpected sign constraint arguments");
  }

  bound = T{0};
  if (positive) {
    bounds.minimum_message = annotation.message;
    bounds.exclusive_min = true;
  } else {
    bounds.maximum_message = annotation.message;
    bounds.exclusive_max = true;
  }

  return true;
}

template <typename T>
bool ApplyBounds(
    const PropertyAnnotation& annotation, PrimitiveType type,
    NumericConstraints<T>& bounds, std::vector<Diagnostic>& diagnostics) {
  const auto name{annotation.name};
  const bool lower{spelling::TakesLowerBound(name)};
  const bool upper{spelling::TakesUpperBound(name)};
  if (!lower && !upper) {
    return ReportError(
        diagnostics, annotation.span,
        "expected @finite, @positive, @negative, @min, @max, @exclusive_min, "
        "@exclusive_max or @range");
  }

  const bool range{name == spelling::kRange};
  if (annotation.arguments.size() != (range ? 2u : 1u)) {
    return ReportError(
        diagnostics, annotation.span, "expected one bound or two for @range");
  }

  if (lower) {
    if (!ReadBound(annotation, 0, type, bounds.minimum, diagnostics)) {
      return false;
    }

    bounds.minimum_message = annotation.message;
    bounds.exclusive_min = name == spelling::kExclusiveMin;
  }

  if (upper) {
    if (!ReadBound(
            annotation, range ? 1 : 0, type, bounds.maximum, diagnostics)) {
      return false;
    }

    bounds.maximum_message = annotation.message;
    bounds.exclusive_max = name == spelling::kExclusiveMax;
  }

  return true;
}

template <typename T>
bool ApplyNumericConstraint(
    const PropertyAnnotation& annotation, PrimitiveType type,
    NumericConstraints<T>& bounds, std::vector<Diagnostic>& diagnostics) {
  if (annotation.name == spelling::kFinite) {
    return ApplyFinite(annotation, bounds, diagnostics);
  }

  if (spelling::IsSignConstraint(annotation.name)) {
    return ApplySign(annotation, bounds, diagnostics);
  }

  return ApplyBounds(annotation, type, bounds, diagnostics);
}

template <typename T>
bool AnalyzeNumericConstraints(
    const PropertyDeclaration& field, PrimitiveType type, Property& property,
    std::vector<Diagnostic>& diagnostics) {
  auto& bounds{property.constraints.emplace<NumericConstraints<T>>()};

  for (const auto& annotation : field.annotations) {
    if (FindRelation(annotation.name)) continue;
    if (!ApplyNumericConstraint(annotation, type, bounds, diagnostics)) {
      return false;
    }
  }

  if (!bounds.IsSatisfiable(type)) {
    return ReportError(
        diagnostics, field.annotations.back().span,
        "validation bounds admit no representable value");
  }

  // Native constants are resolved by bindings. Only literal defaults can be
  // checked against the bounds during semantic analysis.
  if (const auto* value{std::get_if<T>(&property.default_value)}) {
    if (!bounds.AcceptsMinimum(*value) || !bounds.AcceptsMaximum(*value)) {
      return ReportError(
          diagnostics, field.default_span,
          "default value violates validation bounds");
    }
  }

  return true;
}

bool ApplyNonempty(
    const PropertyAnnotation& annotation, LengthConstraints& length,
    std::vector<Diagnostic>& diagnostics) {
  if (length.nonempty || !annotation.arguments.empty()) {
    return ReportError(
        diagnostics, annotation.span,
        "duplicate @nonempty or unexpected arguments");
  }

  length.nonempty = true;
  length.nonempty_message = annotation.message;
  return true;
}

bool ApplyMaxLength(
    const PropertyAnnotation& annotation, LengthConstraints& length,
    std::vector<Diagnostic>& diagnostics) {
  if (annotation.arguments.size() != 1) {
    return ReportError(
        diagnostics, annotation.span,
        "@max_length requires one unsigned integer");
  }

  if (!ReadBound(
          annotation, 0, PrimitiveType::kU64, length.max_length, diagnostics)) {
    return false;
  }

  length.max_length_message = annotation.message;
  return true;
}

bool AnalyzeLengthConstraints(
    const PropertyDeclaration& field, Property& property,
    std::vector<Diagnostic>& diagnostics) {
  auto& length{property.constraints.emplace<LengthConstraints>()};

  for (const auto& annotation : field.annotations) {
    if (FindRelation(annotation.name)) continue;

    if (annotation.name == spelling::kNonempty) {
      if (!ApplyNonempty(annotation, length, diagnostics)) return false;
    } else if (annotation.name == spelling::kMaxLength) {
      if (!ApplyMaxLength(annotation, length, diagnostics)) return false;
    } else {
      return ReportError(
          diagnostics, annotation.span, "expected @nonempty or @max_length");
    }

    if (length.nonempty && length.max_length == 0) {
      return ReportError(
          diagnostics, annotation.span,
          "@nonempty conflicts with @max_length(0)");
    }
  }

  return true;
}

const PrimitiveType* GetScalarType(const Type& type) {
  if (const auto* declared{std::get_if<DeclaredType>(&type)}) {
    return declared->components ? &declared->components->type : nullptr;
  }

  return std::get_if<PrimitiveType>(&type);
}

bool AnalyzeScalarConstraints(
    const PropertyDeclaration& field, PrimitiveType type, Property& property,
    std::vector<Diagnostic>& diagnostics) {
  // Smaller integers share storage, but the declared type still determines
  // which literals and bounds are representable.
  if (IsSignedInteger(type)) {
    return AnalyzeNumericConstraints<std::int64_t>(
        field, type, property, diagnostics);
  }

  if (IsUnsignedInteger(type)) {
    return AnalyzeNumericConstraints<std::uint64_t>(
        field, type, property, diagnostics);
  }

  if (type == PrimitiveType::kF32) {
    return AnalyzeNumericConstraints<float>(field, type, property, diagnostics);
  }

  return AnalyzeNumericConstraints<double>(field, type, property, diagnostics);
}
}  // namespace

bool AnalyzeConstraints(
    const PropertyDeclaration& field, Property& property,
    std::vector<Diagnostic>& diagnostics) {
  // Relationships are resolved once all sibling properties are known.
  if (std::ranges::all_of(field.annotations, [](const auto& annotation) {
        return FindRelation(annotation.name) != nullptr;
      })) {
    return true;
  }

  const auto* declared{std::get_if<DeclaredType>(&property.type)};
  if (declared && declared->is_sized) {
    return AnalyzeLengthConstraints(field, property, diagnostics);
  }

  const auto* scalar{GetScalarType(property.type)};
  if (!scalar || !IsNumericType(*scalar)) {
    return ReportError(
        diagnostics, field.annotations.front().span,
        "validation requires a numeric, @components or @sized type");
  }

  return AnalyzeScalarConstraints(field, *scalar, property, diagnostics);
}
}  // namespace semantic_detail
}  // namespace prism
