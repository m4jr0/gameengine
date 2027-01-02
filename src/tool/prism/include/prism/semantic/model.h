// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_MODEL_H_
#define PRISM_SEMANTIC_MODEL_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/condition.h"
#include "prism/semantic/metadata.h"
#include "prism/semantic/property_authoring.h"
#include "prism/semantic/property_relation.h"
#include "prism/semantic/symbol.h"
#include "prism/semantic/type_reference.h"

namespace prism {
using ConstructorArgument = PrimitiveValue;

struct ConstructorDefault {
  DeclaredType type{};
  std::vector<PrimitiveType> parameter_types{};
  std::vector<ConstructorArgument> arguments{};
};

using DefaultValue = std::variant<
    std::monostate, bool, std::int64_t, std::uint64_t, float, double,
    DeclaredConstant, ConstructorDefault>;

using TypeReference = BasicTypeReference<Type>;

struct PropertyCondition {
  ConditionKind kind{ConditionKind::Comparison};
  std::vector<PropertyCondition> operands{};
  std::string property{};
  PrimitiveValue value{};
  std::string enum_member{};
  bool negated{false};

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
    return !decisive != negated;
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

struct Property {
  std::string name{};
  TypeReference type{};
  DefaultValue default_value{};
  std::vector<PropertyRelation> relations{};
  std::vector<ConditionalRules> conditional{};
  PropertyAuthoring authoring{};
  Metadata metadata{};
};

struct Structure {
  Metadata metadata{};
  std::string name{};
  std::vector<Property> properties{};
  std::size_t declaration_index{0};
};

struct SemanticModel {
  std::vector<DeclaredType> external_types{};
  std::vector<DeclaredType> imports{};
  std::vector<DeclaredConstant> external_constants{};
  std::vector<DeclaredConstant> imported_constants{};
  std::vector<std::string> namespace_segments{};
  std::vector<Structure> structures{};
  std::vector<DeclaredType> enums{};
};

}  // namespace prism

#endif  // PRISM_SEMANTIC_MODEL_H_
