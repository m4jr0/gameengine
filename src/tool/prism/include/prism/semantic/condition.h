// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_CONDITION_H_
#define PRISM_SEMANTIC_CONDITION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/constraints.h"
#include "prism/semantic/property_relation.h"

namespace prism {
inline constexpr std::size_t kMaxConditionDepth{32};

// Each node can be negated. Keep chains of && or || in source order so
// evaluation can short-circuit without nesting once per operator.
enum class ConditionKind { Comparison, All, Any };

struct PropertyCondition {
  ConditionKind kind{ConditionKind::Comparison};
  std::vector<PropertyCondition> operands{};
  std::string property{};
  PrimitiveValue value{};
  std::string enum_member{};
  bool negated{false};

  // !enabled, enabled != true and enabled == false share one scope.
  // Leave the order of compound conditions intact for short-circuiting.
  void NormalizeBooleanComparison() {
    if (auto* expected{std::get_if<bool>(&value)}) {
      *expected = *expected != negated;
      negated = false;
    }
  }

  // Lookup returns an optional primitive value. Missing defaults stay
  // unknown under negation, but another operand can still decide a group.
  template <typename Lookup>
  [[nodiscard]] std::optional<bool> Evaluate(const Lookup& lookup) const {
    if (kind == ConditionKind::Comparison) {
      const auto actual{lookup(property)};
      if (!actual) return std::nullopt;
      return (*actual == value) != negated;
    }

    // One false decides &&, one true decides ||.
    const bool decisive{kind == ConditionKind::Any};
    bool unknown{false};
    for (const auto& operand : operands) {
      const auto result{operand.Evaluate(lookup)};
      if (!result.has_value()) {
        unknown = true;
      } else if (*result == decisive) {
        return decisive != negated;
      }
    }

    if (unknown) return std::nullopt;
    // All operands agreed on the opposite result.
    const bool result{kind == ConditionKind::All};
    return result != negated;
  }

  bool operator==(const PropertyCondition&) const = default;
};

// Rules with the same predicate share an independent set of constraints.
// Presence still needs the authored key, even when a default exists.
struct ConditionalRules {
  PropertyCondition condition{};
  TypeConstraints constraints{};
  std::vector<PropertyRelation> relations{};
  std::optional<ConstraintMessage> required{};
};
}  // namespace prism

#endif  // PRISM_SEMANTIC_CONDITION_H_
