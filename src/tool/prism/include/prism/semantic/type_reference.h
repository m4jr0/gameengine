// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_TYPE_REFERENCE_H_
#define PRISM_SEMANTIC_TYPE_REFERENCE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/constraints.h"

namespace prism {
// Each use of a type owns its arguments and bounds. Two fields can name the
// same declaration without sharing limits, even inside a generic type.
// The compiler owns resolved definitions. Loaded schemas point into a registry.
template <typename Definition>
struct BasicTypeReference {
  Definition definition{};
  std::vector<BasicTypeReference> arguments{};
  // Only integer generic arguments carry a value, e.g. the 4 in Fixed<u8, 4>.
  std::optional<std::variant<std::int64_t, std::uint64_t>> value{};
  TypeConstraints constraints{};

  [[nodiscard]] bool HasConstrainedArguments() const {
    for (const auto& argument : arguments) {
      if (!std::holds_alternative<std::monostate>(argument.constraints) ||
          argument.HasConstrainedArguments()) {
        return true;
      }
    }

    return false;
  }
};
}  // namespace prism

#endif  // PRISM_SEMANTIC_TYPE_REFERENCE_H_
