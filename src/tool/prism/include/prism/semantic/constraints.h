// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_CONSTRAINTS_H_
#define PRISM_SEMANTIC_CONSTRAINTS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstdint>
#include <optional>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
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
}  // namespace prism

#endif  // PRISM_SEMANTIC_CONSTRAINTS_H_
