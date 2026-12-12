// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_MODEL_H_
#define PRISM_SEMANTIC_MODEL_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstdint>
#include <string>
#include <variant>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/type.h"

namespace prism {
using DefaultValue = std::variant<std::monostate, bool, std::int64_t,
                                  std::uint64_t, float, double>;

struct DeclaredType {
  std::string name{};
  std::vector<std::string> namespace_segments{};
  std::string header_path{};
  bool is_external{false};
};

using Type = std::variant<PrimitiveType, DeclaredType>;

struct Property {
  std::string name{};
  Type type{};
  DefaultValue default_value{};
};

struct Structure {
  std::string name{};
  std::vector<Property> properties{};
};

struct SemanticModel {
  std::vector<DeclaredType> external_types{};
  std::vector<DeclaredType> imports{};
  std::vector<std::string> namespace_segments{};
  std::vector<Structure> structures{};
};

}  // namespace prism

#endif  // PRISM_SEMANTIC_MODEL_H_
