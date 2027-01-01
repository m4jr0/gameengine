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

#include "prism/semantic/constraint_message.h"
#include "prism/semantic/type.h"

namespace prism {
template <typename T>
struct NumericConstraints {
  std::optional<T> minimum{};
  std::optional<T> maximum{};

  bool finite{false};
  bool exclusive_min{false};
  bool exclusive_max{false};

  ConstraintMessage finite_message{};
  ConstraintMessage minimum_message{};
  ConstraintMessage maximum_message{};

  [[nodiscard]] bool AcceptsMinimum(T value) const {
    return !minimum || (exclusive_min ? value > *minimum : value >= *minimum);
  }

  [[nodiscard]] bool AcceptsMaximum(T value) const {
    return !maximum || (exclusive_max ? value < *maximum : value <= *maximum);
  }

  [[nodiscard]] bool IsSatisfiable(PrimitiveType type) const {
    if constexpr (std::is_floating_point_v<T>) {
      return HasFloatingPointValue();
    } else {
      return HasIntegerValue(type);
    }
  }

 private:
  // The range is nonempty if its first representable value fits the upper
  // bound.
  [[nodiscard]] bool HasFloatingPointValue() const {
    constexpr auto kInfinity{std::numeric_limits<T>::infinity()};
    const auto limit{finite ? std::numeric_limits<T>::max() : kInfinity};
    auto first{minimum.value_or(-limit)};

    // Step to the next representable number, even when adding 1 would round
    // back to the same value or skip many possible values.
    if (exclusive_min) first = std::nextafter(first, kInfinity);

    return first <= limit && AcceptsMaximum(first);
  }

  [[nodiscard]] bool HasIntegerValue(PrimitiveType type) const {
    const auto range{GetIntegerRange<T>(type)};
    auto first{minimum.value_or(range.lowest)};

    if (exclusive_min) {
      // No successor exists at the largest value of the declared type.
      if (first == range.highest) return false;
      ++first;
    }

    return AcceptsMaximum(first);
  }
};

struct LengthConstraints {
  bool nonempty{false};
  std::optional<std::uint64_t> max_length{};
  std::optional<std::uint64_t> max_length_bytes{};
  ConstraintMessage nonempty_message{};
  ConstraintMessage max_length_message{};
  ConstraintMessage max_length_bytes_message{};
};

using PropertyConstraints = std::variant<
    std::monostate, NumericConstraints<std::int64_t>,
    NumericConstraints<std::uint64_t>, NumericConstraints<float>,
    NumericConstraints<double>, LengthConstraints>;
}  // namespace prism

#endif  // PRISM_SEMANTIC_CONSTRAINTS_H_
