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
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "literal.h"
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
    const ConstraintAnnotation& annotation, std::size_t index,
    PrimitiveType type, std::optional<T>& bound,
    std::vector<Diagnostic>& diagnostics) {
  if (bound) {
    return ReportError(
        diagnostics, annotation.span, "duplicate validation bound");
  }

  const auto argument{annotation.arguments[index]};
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
    const ConstraintAnnotation& annotation, NumericConstraints<T>& bounds,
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
    const ConstraintAnnotation& annotation, NumericConstraints<T>& bounds,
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
    const ConstraintAnnotation& annotation, PrimitiveType type,
    NumericConstraints<T>& bounds, std::vector<Diagnostic>& diagnostics) {
  const auto name{annotation.name};
  const bool lower{spelling::TakesLowerBound(name)};
  const bool upper{spelling::TakesUpperBound(name)};
  if (!lower && !upper) {
    return ReportError(
        diagnostics, annotation.span,
        "expected @finite, @positive, @negative, @min, @max, @exclusive_min, "
        "@exclusive_max, @range, @equal, @not_equal, @zero or @nonzero");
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
bool ApplyEquality(
    const ConstraintAnnotation& annotation, PrimitiveType type,
    NumericConstraints<T>& bounds, std::vector<Diagnostic>& diagnostics) {
  const auto name{annotation.name};
  const bool zero{name == spelling::kZero || name == spelling::kNonzero};
  if (annotation.arguments.size() != (zero ? 0u : 1u)) {
    return ReportError(
        diagnostics, annotation.span,
        zero ? "@zero and @nonzero take no arguments"
             : "@equal and @not_equal require one numeric literal");
  }

  std::optional<T> value{};
  if (zero) {
    value = T{0};
  } else if (!ReadBound(annotation, 0, type, value, diagnostics)) {
    return false;
  }

  if (name == spelling::kEqual || name == spelling::kZero) {
    if (bounds.equal) {
      return ReportError(
          diagnostics, annotation.span, "duplicate equality constraint");
    }
    bounds.equal = *value;
    bounds.equal_message = annotation.message;
  } else if (!bounds.exclusions.emplace(*value, annotation.message).second) {
    return ReportError(
        diagnostics, annotation.span, "duplicate excluded value");
  }

  return true;
}

template <typename T>
bool ApplyNumericConstraint(
    const ConstraintAnnotation& annotation, PrimitiveType type,
    NumericConstraints<T>& bounds, std::vector<Diagnostic>& diagnostics) {
  if (annotation.name == spelling::kFinite) {
    return ApplyFinite(annotation, bounds, diagnostics);
  }

  if (spelling::IsEqualityConstraint(annotation.name)) {
    return ApplyEquality(annotation, type, bounds, diagnostics);
  }

  if (spelling::IsSignConstraint(annotation.name)) {
    return ApplySign(annotation, bounds, diagnostics);
  }

  return ApplyBounds(annotation, type, bounds, diagnostics);
}

template <typename T>
bool AnalyzeNumericConstraints(
    std::span<const ConstraintAnnotation> annotations, PrimitiveType type,
    TypeConstraints& constraints, std::vector<Diagnostic>& diagnostics) {
  if (std::holds_alternative<std::monostate>(constraints)) {
    constraints.emplace<NumericConstraints<T>>();
  }
  auto& bounds{std::get<NumericConstraints<T>>(constraints)};

  for (const auto& annotation : annotations) {
    if (!ApplyNumericConstraint(annotation, type, bounds, diagnostics)) {
      return false;
    }
  }

  if (!bounds.IsSatisfiable(type)) {
    return ReportError(
        diagnostics, annotations.back().span,
        "validation bounds admit no representable value");
  }

  return true;
}

bool ApplyNonempty(
    const ConstraintAnnotation& annotation, LengthConstraints& length,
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
    const ConstraintAnnotation& annotation, LengthConstraints& length,
    std::vector<Diagnostic>& diagnostics) {
  const bool bytes{annotation.name == spelling::kMaxLengthBytes};
  if (annotation.arguments.size() != 1) {
    return ReportError(
        diagnostics, annotation.span,
        bytes ? "@max_length_bytes requires one unsigned integer"
              : "@max_length requires one unsigned integer");
  }

  auto& limit{bytes ? length.max_length_bytes : length.max_length};
  if (!ReadBound(annotation, 0, PrimitiveType::kU64, limit, diagnostics)) {
    return false;
  }

  auto& message{
      bytes ? length.max_length_bytes_message : length.max_length_message};
  message = annotation.message;
  return true;
}

bool AnalyzeLengthConstraints(
    std::span<const ConstraintAnnotation> annotations,
    TypeConstraints& constraints, std::vector<Diagnostic>& diagnostics) {
  if (std::holds_alternative<std::monostate>(constraints)) {
    constraints.emplace<LengthConstraints>();
  }
  auto& length{std::get<LengthConstraints>(constraints)};

  for (const auto& annotation : annotations) {
    if (annotation.name == spelling::kNonempty) {
      if (!ApplyNonempty(annotation, length, diagnostics)) return false;
    } else if (annotation.name == spelling::kMaxLength ||
               annotation.name == spelling::kMaxLengthBytes) {
      if (!ApplyMaxLength(annotation, length, diagnostics)) return false;
    } else {
      return ReportError(
          diagnostics, annotation.span,
          "expected @nonempty, @max_length or @max_length_bytes");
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
    std::span<const ConstraintAnnotation> annotations, PrimitiveType type,
    TypeConstraints& constraints, std::vector<Diagnostic>& diagnostics) {
  // Smaller integers share storage, but the declared type still determines
  // which literals and bounds are representable.
  if (IsSignedInteger(type)) {
    return AnalyzeNumericConstraints<std::int64_t>(
        annotations, type, constraints, diagnostics);
  }

  if (IsUnsignedInteger(type)) {
    return AnalyzeNumericConstraints<std::uint64_t>(
        annotations, type, constraints, diagnostics);
  }

  if (type == PrimitiveType::kF32) {
    return AnalyzeNumericConstraints<float>(
        annotations, type, constraints, diagnostics);
  }

  return AnalyzeNumericConstraints<double>(
      annotations, type, constraints, diagnostics);
}

bool ApplyTypeConstraints(
    std::span<const ConstraintAnnotation> annotations, const Type& type,
    TypeConstraints& constraints, std::vector<Diagnostic>& diagnostics) {
  if (annotations.empty()) return true;

  const auto* declared{std::get_if<DeclaredType>(&type)};
  if (declared && declared->is_sized) {
    return AnalyzeLengthConstraints(annotations, constraints, diagnostics);
  }

  const auto* scalar{GetScalarType(type)};
  if (!scalar || !IsNumericType(*scalar)) {
    return ReportError(
        diagnostics, annotations.front().span,
        "validation requires a numeric, @components or @sized type");
  }

  return AnalyzeScalarConstraints(
      annotations, *scalar, constraints, diagnostics);
}

bool Overlaps(const TypeReference& type, const TypeConstraints& guarded) {
  return std::visit(
      [&](const auto& rules) {
        using Rules = std::decay_t<decltype(rules)>;
        if constexpr (std::is_same_v<Rules, std::monostate>) {
          return true;
        } else if constexpr (std::is_same_v<Rules, LengthConstraints>) {
          const auto& other{std::get<LengthConstraints>(guarded)};
          return !(rules.nonempty && other.max_length == 0) &&
                 !(other.nonempty && rules.max_length == 0);
        } else {
          return rules.Overlaps(
              std::get<Rules>(guarded), *GetScalarType(type.definition));
        }
      },
      type.constraints);
}

// Only literal defaults are known here. Bindings supply native constants.
template <typename T>
bool AcceptsLiteral(
    const NumericConstraints<T>& bounds, const DefaultValue& value) {
  const auto* number{std::get_if<T>(&value)};
  return !number || bounds.Accepts(*number);
}

}  // namespace

bool AcceptsDefault(
    const TypeConstraints& constraints, const DefaultValue& value) {
  return std::visit(
      [&](const auto& rules) {
        if constexpr (requires { AcceptsLiteral(rules, value); }) {
          return AcceptsLiteral(rules, value);
        }
        return true;
      },
      constraints);
}

bool ApplyGuardedConstraint(
    const ConstraintAnnotation& annotation, const TypeReference& type,
    TypeConstraints& constraints, std::vector<Diagnostic>& diagnostics) {
  if (!ApplyTypeConstraints(
          {&annotation, 1}, type.definition, constraints, diagnostics)) {
    return false;
  }

  if (!Overlaps(type, constraints)) {
    return ReportError(
        diagnostics, annotation.span,
        "guarded constraint conflicts with property constraints");
  }
  return true;
}

bool AnalyzeTypeConstraints(
    const TypeExpression& expression, TypeReference& reference,
    std::vector<Diagnostic>& diagnostics) {
  return ApplyTypeConstraints(
      expression.constraints, reference.definition, reference.constraints,
      diagnostics);
}
}  // namespace semantic_detail
}  // namespace prism
