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

namespace prism {
enum class PrimitiveType {
  kBool,
  kS8,
  kS16,
  kS32,
  kS64,
  kU8,
  kU16,
  kU32,
  kU64,
  kF32,
  kF64
};

using DefaultValue = std::variant<std::monostate, bool, std::int64_t,
                                  std::uint64_t, float, double>;

struct Property {
  std::string name{};
  PrimitiveType type{};
  DefaultValue default_value{};
};

struct Structure {
  std::string name{};
  std::vector<Property> properties{};
};

struct SemanticModel {
  std::vector<std::string> namespace_segments{};
  std::vector<Structure> structures{};
};

}  // namespace prism

#endif  // PRISM_SEMANTIC_MODEL_H_
