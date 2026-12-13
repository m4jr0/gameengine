// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_SYMBOL_H_
#define PRISM_SEMANTIC_SYMBOL_H_

#include <string>
#include <variant>
#include <vector>

#include "prism/semantic/type.h"

namespace prism {
struct TypeArgument;

struct DeclaredType {
  std::string name{};
  std::vector<std::string> namespace_segments{};
  std::string header_path{};
  bool is_external{false};
  std::vector<std::vector<PrimitiveType>> constructors{};
  std::vector<std::string> type_parameters{};
  std::vector<TypeArgument> type_arguments{};
};

using Type = std::variant<PrimitiveType, DeclaredType>;

struct TypeArgument {
  Type type{};
};

struct DeclaredConstant {
  std::string name{};
  std::vector<std::string> namespace_segments{};
  Type type{};
};

using Symbol = std::variant<DeclaredType, DeclaredConstant>;
}  // namespace prism

#endif  // PRISM_SEMANTIC_SYMBOL_H_
