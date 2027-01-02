// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_CONSTRAINTS_H_
#define PRISM_SEMANTIC_CONSTRAINTS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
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
  std::optional<T> equal{};
  // Each excluded literal can carry a different diagnostic.
  std::map<T, ConstraintMessage> exclusions{};

  bool finite{false};
  bool exclusive_min{false};
  bool exclusive_max{false};

  ConstraintMessage finite_message{};
  ConstraintMessage minimum_message{};
  ConstraintMessage maximum_message{};
  ConstraintMessage equal_message{};

  [[nodiscard]] bool AcceptsMinimum(T value) const {
    return !minimum || (exclusive_min ? value > *minimum : value >= *minimum);
  }

  [[nodiscard]] bool AcceptsMaximum(T value) const {
    return !maximum || (exclusive_max ? value < *maximum : value <= *maximum);
  }

  [[nodiscard]] bool Accepts(T value) const {
    if constexpr (std::is_floating_point_v<T>) {
      if (std::isnan(value) || (finite && !std::isfinite(value))) return false;
    }

    return AcceptsMinimum(value) &&
           AcceptsMaximum(value) &&
           (!equal || value == *equal) &&
           !exclusions.contains(value);
  }

  struct Extremes {
    T first{};
    T last{};
  };

  // The endpoints are actual permitted values. There may still be holes
  // between them, so use Accepts when checking a particular literal.
  [[nodiscard]] std::optional<Extremes> GetExtremes(PrimitiveType type) const {
    if (equal) {
      if (!Accepts(*equal)) return std::nullopt;
      return Extremes{*equal, *equal};
    }

    auto [first, last]{Domain(type)};
    if (minimum) first = *minimum;
    if (maximum) last = *maximum;

    // Step only past excluded endpoints. Checking first < last before
    // stepping also prevents integer overflow at either end of the domain.
    if (exclusive_min) {
      if (first >= last) return std::nullopt;
      first = StepTowards(first, last);
    }
    if (exclusive_max) {
      if (first >= last) return std::nullopt;
      last = StepTowards(last, first);
    }
    if (first > last) return std::nullopt;

    while (exclusions.contains(first)) {
      if (first == last) return std::nullopt;
      first = StepTowards(first, last);
    }
    while (exclusions.contains(last)) {
      last = StepTowards(last, first);
    }
    return Extremes{first, last};
  }

  // Ordinary and guarded bounds can overlap while their exclusions
  // together remove every shared value. Skip only excluded candidates.
  [[nodiscard]] bool Overlaps(
      const NumericConstraints& other, PrimitiveType type) const {
    const auto left{GetExtremes(type)};
    const auto right{other.GetExtremes(type)};
    if (!left || !right) return false;

    auto first{std::max(left->first, right->first)};
    const auto last{std::min(left->last, right->last)};
    if (first > last) return false;

    while (exclusions.contains(first) || other.exclusions.contains(first)) {
      if (first == last) return false;
      first = StepTowards(first, last);
    }
    return true;
  }

  // A guard may tighten a bound. Only identical endpoints with the same
  // inclusivity repeat a rule, e.g. @positive and @exclusive_min(0).
  [[nodiscard]] bool RepeatsRule(const NumericConstraints& base) const {
    if (finite && base.finite) return true;
    if (equal && equal == base.equal) return true;
    if (minimum &&
        minimum == base.minimum &&
        exclusive_min == base.exclusive_min) {
      return true;
    }
    if (maximum &&
        maximum == base.maximum &&
        exclusive_max == base.exclusive_max) {
      return true;
    }

    // Probe the smaller set. A guard may accumulate many exclusions.
    const auto& left{exclusions};
    const auto& right{base.exclusions};
    const auto& smaller{left.size() < right.size() ? left : right};
    const auto& larger{left.size() < right.size() ? right : left};
    return std::ranges::any_of(smaller, [&](const auto& entry) {
      return larger.contains(entry.first);
    });
  }

  [[nodiscard]] bool IsSatisfiable(PrimitiveType type) const {
    return GetExtremes(type).has_value();
  }

 private:
  [[nodiscard]] Extremes Domain(PrimitiveType type) const {
    if constexpr (std::is_floating_point_v<T>) {
      const auto limit{
          finite ? std::numeric_limits<T>::max()
                 : std::numeric_limits<T>::infinity()};
      return {-limit, limit};
    } else {
      const auto range{GetIntegerRange<T>(type)};
      return {range.lowest, range.highest};
    }
  }

  static T StepTowards(T from, T to) {
    if constexpr (std::is_floating_point_v<T>) {
      // Adding 1 could skip valid floats or round back to the same value.
      return std::nextafter(from, to);
    } else {
      return from < to ? from + 1 : from - 1;
    }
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

using TypeConstraints = std::variant<
    std::monostate, NumericConstraints<std::int64_t>,
    NumericConstraints<std::uint64_t>, NumericConstraints<float>,
    NumericConstraints<double>, LengthConstraints>;

// An unconditional rule applies inside every guard. Distinct guards may
// describe independent cases, so only compare each one with the base.
[[nodiscard]] inline const char* FindGuardConflict(
    const TypeConstraints& base, const TypeConstraints& guarded,
    const PrimitiveType* scalar) {
  if (std::holds_alternative<std::monostate>(base)) return nullptr;

  return std::visit(
      [&](const auto& rules) -> const char* {
        using Rules = std::decay_t<decltype(rules)>;
        if constexpr (std::is_same_v<Rules, LengthConstraints>) {
          const auto& ordinary{std::get<Rules>(base)};
          if ((rules.nonempty && ordinary.nonempty) ||
              (rules.max_length && rules.max_length == ordinary.max_length) ||
              (rules.max_length_bytes &&
               rules.max_length_bytes == ordinary.max_length_bytes)) {
            return "duplicate unconditional length rule under @when";
          }
          if ((rules.nonempty && ordinary.max_length == 0) ||
              (ordinary.nonempty && rules.max_length == 0)) {
            return "@nonempty conflicts with @max_length(0) under @when";
          }
        } else if constexpr (!std::is_same_v<Rules, std::monostate>) {
          const auto& ordinary{std::get<Rules>(base)};
          if (rules.RepeatsRule(ordinary)) {
            return "duplicate unconditional numeric rule under @when";
          }
          if (!scalar || !rules.Overlaps(ordinary, *scalar)) {
            return "no representable value satisfies both unconditional and "
                   "guarded rules";
          }
        }
        return nullptr;
      },
      guarded);
}
}  // namespace prism

#endif  // PRISM_SEMANTIC_CONSTRAINTS_H_
