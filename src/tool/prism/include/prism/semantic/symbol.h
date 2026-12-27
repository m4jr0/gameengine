// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_SYMBOL_H_
#define PRISM_SEMANTIC_SYMBOL_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/type.h"

namespace prism {
using PrimitiveValue =
    std::variant<bool, std::int64_t, std::uint64_t, float, double>;

struct TypeArgument;

struct GenericParameter {
  std::string name{};
  std::optional<PrimitiveType> value_type{};
};

// Named scalar members in authored order. Native storage order is independent.
struct Components {
  PrimitiveType type{};
  std::vector<std::string> names{};
};

struct DeclaredType {
  std::string name{};
  std::vector<std::string> namespace_segments{};
  std::string header_path{};
  std::vector<std::vector<PrimitiveType>> constructors{};
  std::vector<GenericParameter> type_parameters{};
  std::vector<TypeArgument> type_arguments{};
  bool is_external{false};
  bool is_sized{false};
  std::optional<Components> components{};
};

using Type = std::variant<PrimitiveType, DeclaredType>;

struct TypeArgument {
  Type type{};
  std::optional<std::variant<std::int64_t, std::uint64_t>> value{};
};

struct DeclaredConstant {
  std::string name{};
  std::vector<std::string> namespace_segments{};
  Type type{};
};

using Symbol = std::variant<DeclaredType, DeclaredConstant>;
}  // namespace prism

#endif  // PRISM_SEMANTIC_SYMBOL_H_
