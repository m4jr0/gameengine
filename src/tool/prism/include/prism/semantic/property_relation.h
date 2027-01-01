// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_PROPERTY_RELATION_H_
#define PRISM_SEMANTIC_PROPERTY_RELATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cassert>
#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/constraint_message.h"
#include "prism/semantic/constraints.h"
#include "prism/semantic/symbol.h"
#include "prism/validation.h"

namespace prism {
struct RelationKind {
  std::string_view name;
  ValidationRule rule;
  const char* cpp_name;
};

inline constexpr RelationKind kRelationKinds[]{
    {"less_than", ValidationRule::LessThan, "LessThan"},
    {"less_equal", ValidationRule::LessEqual, "LessEqual"},
    {"greater_than", ValidationRule::GreaterThan, "GreaterThan"},
    {"greater_equal", ValidationRule::GreaterEqual, "GreaterEqual"},
    {"not_equal_if", ValidationRule::NotEqualIf, "NotEqualIf"},
    {"equal_if", ValidationRule::EqualIf, "EqualIf"},
    {"positive_if", ValidationRule::PositiveIf, "PositiveIf"},
    {"negative_if", ValidationRule::NegativeIf, "NegativeIf"},
    {"nonzero_if", ValidationRule::NonzeroIf, "NonzeroIf"},
    {"zero_if", ValidationRule::ZeroIf, "ZeroIf"},
    {"nonempty_if", ValidationRule::NonemptyIf, "NonemptyIf"},
    {"required_if", ValidationRule::RequiredIf, "RequiredIf"},
};

[[nodiscard]] constexpr const RelationKind* FindRelation(
    std::string_view name) {
  for (const auto& kind : kRelationKinds) {
    if (kind.name == name) return &kind;
  }

  return nullptr;
}

struct PropertyRelation {
  const RelationKind* kind{nullptr};
  std::string other{};
  // In @positive_if(type, LightType.Spot), Spot is the trigger.
  PrimitiveValue trigger{};
  // In @equal_if(format, TextureFormat.Rgb8, 3), the expected value is 3.
  PrimitiveValue expected{};
  std::string enum_member{};
  ConstraintMessage message{};

  [[nodiscard]] constexpr bool IsConditional() const noexcept {
    return prism::IsConditional(kind->rule);
  }

  [[nodiscard]] constexpr bool ChecksEquality() const noexcept {
    return prism::IsEqualityRule(kind->rule);
  }

  [[nodiscard]] constexpr std::size_t ArgumentCount() const noexcept {
    if (ChecksEquality()) return 3;
    return IsConditional() ? 2 : 1;
  }

  [[nodiscard]] constexpr bool ChecksPresence() const noexcept {
    return prism::IsPresenceRule(kind->rule);
  }

  [[nodiscard]] constexpr bool ChecksLength() const noexcept {
    return prism::IsLengthRule(kind->rule);
  }

  [[nodiscard]] bool AcceptsTypes(
      const PrimitiveType* source, bool sized, PrimitiveType target) const {
    if (!IsConditional()) {
      return source && IsNumericType(*source) && *source == target;
    }

    if (!IsSignedInteger(target) && !IsUnsignedInteger(target)) return false;
    if (ChecksPresence()) return true;
    if (ChecksLength()) return sized;
    if (!source || !IsNumericType(*source)) return false;

    return !RequiresSignedValue(kind->rule) || !IsUnsignedInteger(*source);
  }

  template <typename T>
  [[nodiscard]] bool ConflictsWith(
      const NumericConstraints<T>& bounds, PrimitiveType type) const {
    if (kind->rule == ValidationRule::EqualIf) {
      return !bounds.Accepts(std::get<T>(expected));
    }
    if (kind->rule == ValidationRule::ZeroIf) return !bounds.Accepts(T{0});

    // A sign or inequality test can succeed if either endpoint passes.
    const auto limits{bounds.GetExtremes(type)};
    if (!limits) return true;
    if (kind->rule == ValidationRule::NotEqualIf) {
      const auto excluded{std::get<T>(expected)};
      return limits->first == excluded && limits->last == excluded;
    }

    return !SatisfiesConditionalRule(kind->rule, limits->first) &&
           !SatisfiesConditionalRule(kind->rule, limits->last);
  }

  [[nodiscard]] bool ConflictsWith(
      const TypeConstraints& constraints, bool required,
      const PrimitiveType* source) const {
    if (ChecksPresence()) return required;

    if (source && IsConditional()) {
      return std::visit(
          [this, source](const auto& bounds) {
            if constexpr (requires { ConflictsWith(bounds, *source); }) {
              return ConflictsWith(bounds, *source);
            }
            return false;
          },
          constraints);
    }

    const auto* length{std::get_if<LengthConstraints>(&constraints)};
    return ChecksLength() &&
           length &&
           (length->nonempty || length->max_length == 0);
  }

  [[nodiscard]] bool ConflictsWith(const PropertyRelation& prior) const {
    if (other != prior.other || trigger != prior.trigger) return false;

    // A trigger may exclude several distinct values.
    if (kind->rule == ValidationRule::NotEqualIf && kind == prior.kind) {
      return expected == prior.expected;
    }

    if (kind == prior.kind) return true;

    // Case: two conditional constraints share the same trigger.
    //
    // For example, when foo == 2:
    //   @positive_if(foo, 2) + @nonzero_if(foo, 2) is redundant.
    //   A positive value is necessarily nonzero.
    //
    //   @positive_if(foo, 2) + @negative_if(foo, 2) is contradictory.
    //   A value cannot be both positive and negative.
    //
    // Presence constraints are independent of value constraints.
    // For example:
    //   @required_if(foo, 2)
    //   @positive_if(foo, 2)
    //   property f32 bar = 1.0;
    //
    // When foo == 2:
    //   @required_if requires bar to be explicitly provided,
    //   even though its default value is already positive.
    //   @positive_if requires its value to be strictly positive.
    //
    // Neither constraint implies the other.
    //
    // A property can be both required and constrained to a positive value.
    return IsConditional() &&
           prior.IsConditional() &&
           !ChecksPresence() &&
           !prior.ChecksPresence();
  }

  [[nodiscard]] bool Accepts(
      const PrimitiveValue& value, const PrimitiveValue& reference) const {
    if (IsConditional()) {
      // A conditional constraint only applies when the other field matches.
      if (reference != trigger) return true;

      if (ChecksEquality()) {
        return kind->rule == ValidationRule::EqualIf ? value == expected
                                                     : value != expected;
      }

      return std::visit(
          [this](auto number) {
            return SatisfiesConditionalRule(kind->rule, number);
          },
          value);
    }

    // AcceptsTypes requires the same primitive type on both sides.
    assert(
        value.index() == reference.index() &&
        "PropertyRelation::Accepts: comparison operands must have the same "
        "primitive type");

    return std::visit(
        [this, &reference](auto number) {
          const auto limit{std::get<decltype(number)>(reference)};
          return SatisfiesComparisonRule(kind->rule, number, limit);
        },
        value);
  }
};

}  // namespace prism

#endif  // PRISM_SEMANTIC_PROPERTY_RELATION_H_
