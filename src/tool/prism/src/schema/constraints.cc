// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Header. /////////////////////////////////////////////////////////////////////
#include "decode.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cmath>
#include <stdexcept>
#include <type_traits>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
namespace schema {
namespace detail {
namespace {
template <typename T>
NumericConstraints<T> DecodeBounds(const Json& rules, PrimitiveType type) {
  NumericConstraints<T> bounds{};
  for (const auto& [key, value] : rules.items()) {
    if ((key == "min" || key == "exclusive_min") && !bounds.minimum) {
      bounds.exclusive_min = key == "exclusive_min";
      bounds.minimum = std::get<T>(DecodeLiteral(value, type));
    } else if ((key == "max" || key == "exclusive_max") && !bounds.maximum) {
      bounds.exclusive_max = key == "exclusive_max";
      bounds.maximum = std::get<T>(DecodeLiteral(value, type));
    } else if (key == "finite" && IsFloatingPoint(type) && value == true) {
      bounds.finite = true;
    } else {
      throw std::runtime_error("invalid numeric constraint " + key);
    }
  }

  if (!bounds.IsSatisfiable(type))
    throw std::runtime_error("validation bounds admit no representable value");
  return bounds;
}

LengthConstraints DecodeLength(const Json& rules) {
  LengthConstraints length{};
  for (const auto& [key, value] : rules.items()) {
    if (key == "nonempty" && value == true) {
      length.nonempty = true;
    } else if (key == "max_length" && value.is_number_unsigned()) {
      length.max_length = value.get<std::uint64_t>();
    } else {
      throw std::runtime_error("invalid length constraint " + key);
    }
  }

  if (length.nonempty && length.max_length == 0)
    throw std::runtime_error("nonempty conflicts with max_length of zero");
  return length;
}

template <typename T>
void CheckBounds(
    const NumericConstraints<T>& bounds, const PrimitiveValue& value) {
  const auto* number{std::get_if<T>(&value)};
  if (!number) throw std::runtime_error("incorrect numeric type");
  if constexpr (std::is_floating_point_v<T>) {
    if (bounds.finite && !std::isfinite(*number))
      throw ConstraintError({ValidationRule::Finite, *number});
  }

  // Positive comparisons also reject NaN for one-sided bounds.
  if (!bounds.AcceptsMinimum(*number))
    throw ConstraintError(
        {bounds.exclusive_min ? ValidationRule::ExclusiveMinimum
                              : ValidationRule::Minimum,
         *number, *bounds.minimum});
  if (!bounds.AcceptsMaximum(*number))
    throw ConstraintError(
        {bounds.exclusive_max ? ValidationRule::ExclusiveMaximum
                              : ValidationRule::Maximum,
         *number, *bounds.maximum});
}

std::string Describe(Violation violation) {
  char message[128]{};
  const auto size{violation.Format(message, sizeof(message))};
  return {message, size};
}
}  // namespace

ConstraintError::ConstraintError(Violation failure)
    : std::runtime_error{Describe(failure)}, violation{failure} {}

PropertyConstraints DecodeConstraints(const Json& rules, const Type& type) {
  if (!rules.is_object() || rules.empty())
    throw std::runtime_error("expected a nonempty constraints object");
  if (type.is_sized) return DecodeLength(rules);
  if (!type.components && (!type.primitive || !IsNumericType(*type.primitive)))
    throw std::runtime_error("constraints unsupported for " + type.name);

  const auto primitive{
      type.components ? type.components->type : *type.primitive};
  if (IsSignedInteger(primitive))
    return DecodeBounds<std::int64_t>(rules, primitive);
  if (IsUnsignedInteger(primitive))
    return DecodeBounds<std::uint64_t>(rules, primitive);
  if (primitive == PrimitiveType::kF32)
    return DecodeBounds<float>(rules, primitive);
  return DecodeBounds<double>(rules, primitive);
}

void CheckNumeric(
    const PropertyConstraints& rules, const PrimitiveValue& value) {
  if (std::holds_alternative<std::monostate>(rules)) return;

  std::visit(
      [&](const auto& bounds) {
        if constexpr (requires { CheckBounds(bounds, value); }) {
          CheckBounds(bounds, value);
        }
      },
      rules);
}
}  // namespace detail
}  // namespace schema
}  // namespace prism
