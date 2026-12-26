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

#include "prism/semantic/symbol.h"

namespace prism {
using ConstructorArgument = PrimitiveValue;

struct ConstructorDefault {
  DeclaredType type{};
  std::vector<PrimitiveType> parameter_types{};
  std::vector<ConstructorArgument> arguments{};
};

using DefaultValue =
    std::variant<std::monostate, bool, std::int64_t, std::uint64_t, float,
                 double, DeclaredConstant, ConstructorDefault>;

// Both endpoints are inclusive and use the property's literal representation.
// Keep integer bounds exact, including values beyond the precision of f64.
template <typename T>
struct NumericConstraints {
  std::optional<T> minimum{};
  std::optional<T> maximum{};
  bool finite{false};
};

struct LengthConstraints {
  bool nonempty{false};
  std::optional<std::uint64_t> max_length{};
};

using PropertyConstraints =
    std::variant<std::monostate, NumericConstraints<std::int64_t>,
                 NumericConstraints<std::uint64_t>, NumericConstraints<float>,
                 NumericConstraints<double>, LengthConstraints>;

struct Property {
  std::string name{};
  Type type{};
  DefaultValue default_value{};
  PropertyConstraints constraints{};
};

struct Structure {
  std::string name{};
  std::vector<Property> properties{};
  // Dependency ordering can move a structure ahead of its declaration.
  std::size_t declaration_index{0};
};

struct SemanticModel {
  std::vector<DeclaredType> external_types{};
  std::vector<DeclaredType> imports{};
  std::vector<DeclaredConstant> external_constants{};
  std::vector<DeclaredConstant> imported_constants{};
  std::vector<std::string> namespace_segments{};
  std::vector<Structure> structures{};
};

}  // namespace prism

#endif  // PRISM_SEMANTIC_MODEL_H_
