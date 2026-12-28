// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_CONSTRAINTS_H_
#define PRISM_SEMANTIC_CONSTRAINTS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/constraint_message.h"
#include "prism/semantic/symbol.h"
#include "prism/validation.h"

namespace prism {
// Bounds use the property's literal representation.
// Keep integer bounds exact, including values beyond the precision of f64.
template <typename T>
struct NumericConstraints {
  std::optional<T> minimum{};
  std::optional<T> maximum{};
  bool finite{false};
  bool exclusive_min{false};
  bool exclusive_max{false};
  ConstraintMessage finite_message{};
  ConstraintMessage minimum_message{};
  ConstraintMessage maximum_message{};

  [[nodiscard]] bool AcceptsMinimum(T value) const {
    return !minimum || (exclusive_min ? value > *minimum : value >= *minimum);
  }

  [[nodiscard]] bool AcceptsMaximum(T value) const {
    return !maximum || (exclusive_max ? value < *maximum : value <= *maximum);
  }

  // Check for a representable value, including adjacent open endpoints.
  [[nodiscard]] bool IsSatisfiable(PrimitiveType type) const {
    if constexpr (std::is_floating_point_v<T>) {
      const auto limit{
          finite ? std::numeric_limits<T>::max()
                 : std::numeric_limits<T>::infinity()};
      const auto first{
          exclusive_min
              ? std::nextafter(*minimum, std::numeric_limits<T>::infinity())
              : minimum.value_or(-limit)};
      return first <= limit && AcceptsMaximum(first);
    } else {
      constexpr auto kAllBits{std::numeric_limits<std::uint64_t>::max()};
      const auto last{static_cast<T>(kAllBits >> (64 - GetPrecision(type)))};
      const T lowest{std::is_signed_v<T> ? static_cast<T>(-1 - last) : T{0}};
      auto first{minimum.value_or(lowest)};
      if (exclusive_min) {
        if (first == last) return false;
        ++first;
      }
      return AcceptsMaximum(first);
    }
  }
};

struct RelationKind {
  std::string_view name;
  ValidationRule rule;
  const char* cpp_name;
  const char* comparison;
};

inline constexpr RelationKind kRelationKinds[]{
    {"less_than", ValidationRule::LessThan, "LessThan", "<"},
    {"less_equal", ValidationRule::LessEqual, "LessEqual", "<="},
    {"greater_than", ValidationRule::GreaterThan, "GreaterThan", ">"},
    {"greater_equal", ValidationRule::GreaterEqual, "GreaterEqual", ">="},
    {"positive_if", ValidationRule::PositiveIf, "PositiveIf", nullptr},
};

[[nodiscard]] inline const RelationKind* FindRelation(std::string_view name) {
  for (const auto& kind : kRelationKinds)
    if (kind.name == name) return &kind;
  return nullptr;
}

struct PropertyRelation {
  const RelationKind* kind{nullptr};
  std::string other{};
  PrimitiveValue trigger{};
  std::string enum_member{};
  ConstraintMessage message{};

  [[nodiscard]] bool IsConditional() const {
    return kind->rule == ValidationRule::PositiveIf;
  }

  [[nodiscard]] bool AcceptsTypes(
      PrimitiveType source, PrimitiveType target) const {
    if (!IsNumericType(source)) return false;
    return IsConditional()
               ? IsSignedInteger(target) || IsUnsignedInteger(target)
               : source == target;
  }

  [[nodiscard]] bool Accepts(
      const PrimitiveValue& value, const PrimitiveValue& reference) const {
    if (IsConditional() && reference != trigger) return true;
    return std::visit(
        [&](auto number) {
          if (IsConditional()) return number > 0;
          const auto limit{std::get<decltype(number)>(reference)};
          switch (kind->rule) {
            case ValidationRule::LessThan:
              return number < limit;
            case ValidationRule::LessEqual:
              return number <= limit;
            case ValidationRule::GreaterThan:
              return number > limit;
            case ValidationRule::GreaterEqual:
              return number >= limit;
            default:
              return false;
          }
        },
        value);
  }
};

struct LengthConstraints {
  bool nonempty{false};
  std::optional<std::uint64_t> max_length{};
  ConstraintMessage nonempty_message{};
  ConstraintMessage max_length_message{};
};

using PropertyConstraints =
    std::variant<std::monostate, NumericConstraints<std::int64_t>,
                 NumericConstraints<std::uint64_t>, NumericConstraints<float>,
                 NumericConstraints<double>, LengthConstraints>;
}  // namespace prism

#endif  // PRISM_SEMANTIC_CONSTRAINTS_H_
