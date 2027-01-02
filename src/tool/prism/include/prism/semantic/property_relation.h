// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_PROPERTY_RELATION_H_
#define PRISM_SEMANTIC_PROPERTY_RELATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cassert>
#include <string>
#include <string_view>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/constraint_message.h"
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
  ConstraintMessage message{};

  [[nodiscard]] static bool AcceptsTypes(
      PrimitiveType source, PrimitiveType target) noexcept {
    return IsNumericType(source) && source == target;
  }

  [[nodiscard]] bool ConflictsWith(const PropertyRelation& prior) const {
    return kind == prior.kind && other == prior.other;
  }

  [[nodiscard]] bool Accepts(
      const PrimitiveValue& value, const PrimitiveValue& reference) const {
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
