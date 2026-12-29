// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_PROPERTY_RELATION_H_
#define PRISM_SEMANTIC_PROPERTY_RELATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <string_view>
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
  const char* comparison;
};

inline constexpr RelationKind kRelationKinds[]{
    {"less_than", ValidationRule::LessThan, "LessThan", "<"},
    {"less_equal", ValidationRule::LessEqual, "LessEqual", "<="},
    {"greater_than", ValidationRule::GreaterThan, "GreaterThan", ">"},
    {"greater_equal", ValidationRule::GreaterEqual, "GreaterEqual", ">="},
    {"positive_if", ValidationRule::PositiveIf, "PositiveIf", nullptr},
    {"negative_if", ValidationRule::NegativeIf, "NegativeIf", nullptr},
    {"nonzero_if", ValidationRule::NonzeroIf, "NonzeroIf", nullptr},
    {"zero_if", ValidationRule::ZeroIf, "ZeroIf", nullptr},
    {"nonempty_if", ValidationRule::NonemptyIf, "NonemptyIf", nullptr},
    {"required_if", ValidationRule::RequiredIf, "RequiredIf", nullptr},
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
  std::string enum_member{};
  ConstraintMessage message{};

  [[nodiscard]] constexpr bool IsConditional() const noexcept {
    return prism::IsConditional(kind->rule);
  }

  [[nodiscard]] constexpr bool ChecksPresence() const noexcept {
    return prism::IsPresenceRule(kind->rule);
  }

  [[nodiscard]] constexpr bool ChecksLength() const noexcept {
    return prism::IsLengthRule(kind->rule);
  }

  [[nodiscard]] bool AcceptsTypes(
      const PrimitiveType* source, bool sized, PrimitiveType target) const {
    if (!IsConditional())
      return source && IsNumericType(*source) && *source == target;

    if (!IsSignedInteger(target) && !IsUnsignedInteger(target)) return false;
    if (ChecksPresence()) return true;
    if (ChecksLength()) return sized;
    if (!source || !IsNumericType(*source)) return false;
    return kind->rule != ValidationRule::NegativeIf ||
           !IsUnsignedInteger(*source);
  }

  [[nodiscard]] bool ConflictsWith(
      const PropertyConstraints& constraints, bool required) const {
    if (ChecksPresence()) return required;
    const auto* length{std::get_if<LengthConstraints>(&constraints)};
    return ChecksLength() &&
           length &&
           (length->nonempty || length->max_length == 0);
  }

  [[nodiscard]] bool ConflictsWith(const PropertyRelation& prior) const {
    if (other != prior.other || trigger != prior.trigger) return false;
    if (kind == prior.kind) return true;
    // For the same trigger, two sign tests are redundant or contradictory.
    return IsConditional() &&
           prior.IsConditional() &&
           !ChecksPresence() &&
           !prior.ChecksPresence();
  }

  [[nodiscard]] bool Accepts(
      const PrimitiveValue& value, const PrimitiveValue& reference) const {
    // A conditional constraint only applies when the other field matches.
    if (IsConditional()) {
      if (reference != trigger) return true;

      return std::visit(
          [this](auto number) {
            return SatisfiesConditionalRule(kind->rule, number);
          },
          value);
    }

    return std::visit(
        [&](auto number) {
          // AcceptsTypes requires the same primitive type on both sides.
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

}  // namespace prism

#endif  // PRISM_SEMANTIC_PROPERTY_RELATION_H_
