// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_NUMERIC_CONSTANTS_H_
#define PRISM_FRONTEND_NUMERIC_CONSTANTS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <array>
#include <concepts>
#include <numbers>
#include <optional>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
namespace semantic_detail {
template <typename T>
concept Numeric =
    std::floating_point<T> || (std::integral<T> && !std::same_as<T, bool>);

template <Numeric T>
struct NumericConstant {
  std::string_view name;
  T value;
};

// Integral types currently have no named bounds.
template <typename T>
inline constexpr std::array<NumericConstant<T>, 0> kBoundConstants{};

template <std::floating_point T>
inline constexpr auto kBoundConstants<T>{std::to_array<NumericConstant<T>>({
    {"half_pi", std::numbers::pi_v<T> / 2},
    {"pi", std::numbers::pi_v<T>},
    {"two_pi", std::numbers::pi_v<T> * 2},
})};

template <Numeric T>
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
