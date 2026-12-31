// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_NUMERIC_CONSTANTS_H_
#define PRISM_FRONTEND_NUMERIC_CONSTANTS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <array>
#include <concepts>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
namespace semantic_detail {
template <typename T>
struct NumericConstant {
  std::string_view name;
  T value;
};

template <typename T>
inline constexpr std::array<NumericConstant<T>, 0> kNumericConstants{};

template <>
inline constexpr auto kNumericConstants<bool>{
    std::to_array<NumericConstant<bool>>({
        {"bool_min", false},
        {"bool_max", true},
    })};

// Integer constants use Prism's literal storage. Check the destination width
// before assigning a value to a narrower property.
template <>
inline constexpr auto kNumericConstants<std::int64_t>{
    std::to_array<NumericConstant<std::int64_t>>({
        {"s8_min", std::numeric_limits<std::int8_t>::min()},
        {"s8_max", std::numeric_limits<std::int8_t>::max()},
        {"s16_min", std::numeric_limits<std::int16_t>::min()},
        {"s16_max", std::numeric_limits<std::int16_t>::max()},
        {"s32_min", std::numeric_limits<std::int32_t>::min()},
        {"s32_max", std::numeric_limits<std::int32_t>::max()},
        {"s64_min", std::numeric_limits<std::int64_t>::min()},
        {"s64_max", std::numeric_limits<std::int64_t>::max()},
    })};

template <>
inline constexpr auto kNumericConstants<std::uint64_t>{
    std::to_array<NumericConstant<std::uint64_t>>({
        {"u8_min", std::numeric_limits<std::uint8_t>::min()},
        {"u8_max", std::numeric_limits<std::uint8_t>::max()},
        {"u16_min", std::numeric_limits<std::uint16_t>::min()},
        {"u16_max", std::numeric_limits<std::uint16_t>::max()},
        {"u32_min", std::numeric_limits<std::uint32_t>::min()},
        {"u32_max", std::numeric_limits<std::uint32_t>::max()},
        {"u64_min", std::numeric_limits<std::uint64_t>::min()},
        {"u64_max", std::numeric_limits<std::uint64_t>::max()},
    })};

template <std::floating_point T>
inline constexpr auto kNumericConstants<T>{std::to_array<NumericConstant<T>>({
    // Match Comet's primitive.h. min is the smallest positive normal value,
    // lowest is the most negative finite value.
    {std::same_as<T, float> ? "f32_min" : "f64_min",
     std::numeric_limits<T>::min()},
    {std::same_as<T, float> ? "f32_max" : "f64_max",
     std::numeric_limits<T>::max()},
    {std::same_as<T, float> ? "f32_lowest" : "f64_lowest",
     std::numeric_limits<T>::lowest()},
    {"half_pi", std::numbers::pi_v<T> / 2},
    {"pi", std::numbers::pi_v<T>},
    {"two_pi", std::numbers::pi_v<T> * 2},
})};

template <typename T>
[[nodiscard]] constexpr std::optional<T> FindNumericConstant(
    std::string_view name) {
  for (const auto& constant : kNumericConstants<T>) {
    if (constant.name == name) return constant.value;
  }

  return std::nullopt;
}
}  // namespace semantic_detail
}  // namespace prism

#endif  // PRISM_FRONTEND_NUMERIC_CONSTANTS_H_
