// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_NUMERIC_CONSTANTS_H_
#define PRISM_FRONTEND_NUMERIC_CONSTANTS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <concepts>
#include <numbers>
#include <optional>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
namespace semantic_detail {
// Bounds must be known during analysis. Native constants are resolved later
// by the generator and cannot participate in these comparisons.
template <std::floating_point T>
struct NumericConstant {
  std::string_view name;
  T value;
};

// Compute directly at the property's precision, including vector components.
template <std::floating_point T>
inline constexpr NumericConstant<T> kBoundConstants[]{
    {"half_pi", std::numbers::pi_v<T> / 2},
    {"pi", std::numbers::pi_v<T>},
    {"two_pi", std::numbers::pi_v<T> * 2},
};

template <std::floating_point T>
[[nodiscard]] constexpr std::optional<T> FindBoundConstant(
    std::string_view name) {
  for (const auto& constant : kBoundConstants<T>) {
    if (constant.name == name) return constant.value;
  }

  return std::nullopt;
}
}  // namespace semantic_detail
}  // namespace prism

#endif  // PRISM_FRONTEND_NUMERIC_CONSTANTS_H_
