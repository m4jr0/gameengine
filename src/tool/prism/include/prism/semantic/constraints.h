// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_CONSTRAINTS_H_
#define PRISM_SEMANTIC_CONSTRAINTS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <type_traits>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/type.h"

namespace prism {
// Bounds use the property's literal representation.
// Keep integer bounds exact, including values beyond the precision of f64.
template <typename T>
struct NumericConstraints {
  std::optional<T> minimum{};
  std::optional<T> maximum{};
  bool finite{false};
  bool exclusive_min{false};
  bool exclusive_max{false};

  [[nodiscard]] bool AcceptsMinimum(T value) const {
    return !minimum || (exclusive_min ? value > *minimum : value >= *minimum);
  }

  [[nodiscard]] bool AcceptsMaximum(T value) const {
    return !maximum || (exclusive_max ? value < *maximum : value <= *maximum);
  }

  // Check for a representable value, including adjacent open endpoints.
  [[nodiscard]] bool IsSatisfiable(PrimitiveType type) const {
    if constexpr (std::is_floating_point_v<T>) {
      const auto limit{
          finite ? std::numeric_limits<T>::max()
                 : std::numeric_limits<T>::infinity()};
      const auto first{
          exclusive_min
              ? std::nextafter(*minimum, std::numeric_limits<T>::infinity())
              : minimum.value_or(-limit)};
      return first <= limit && AcceptsMaximum(first);
    } else {
      constexpr auto kAllBits{std::numeric_limits<std::uint64_t>::max()};
      const auto last{static_cast<T>(kAllBits >> (64 - GetPrecision(type)))};
      const T lowest{std::is_signed_v<T> ? static_cast<T>(-1 - last) : T{0}};
      auto first{minimum.value_or(lowest)};
      if (exclusive_min) {
        if (first == last) return false;
        ++first;
      }
      return AcceptsMaximum(first);
    }
  }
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
