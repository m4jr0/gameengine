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
#include <cstddef>
#include <cstdint>
#include <optional>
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

  DefaultValue literal{};
  if (!AnalyzeDefault(annotation.arguments[index], type, literal) ||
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
    if (name == "finite") {
      if (!IsFloatingPoint(type) || !annotation.arguments.empty()) {
        return ReportError(diagnostics, annotation.span,
                           "@finite requires a float and no arguments");
      }
      if (bounds.finite) {
        return ReportError(diagnostics, annotation.span, "duplicate @finite");
      }

      bounds.finite = true;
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
    if (annotation.name == "nonempty") {
      if (length.nonempty || !annotation.arguments.empty()) {
        return ReportError(diagnostics, annotation.span,
                           "duplicate @nonempty or unexpected arguments");
      }
      length.nonempty = true;
    } else if (annotation.name == "max_length") {
      if (annotation.arguments.size() != 1) {
        return ReportError(diagnostics, annotation.span,
                           "@max_length requires one unsigned integer");
      }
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
  if (field.annotations.empty()) return true;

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
}  // namespace semantic_detail
}  // namespace prism
