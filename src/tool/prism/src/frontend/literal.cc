// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "literal.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <charconv>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "numeric_constants.h"
#include "prism/ascii.h"
#include "spelling.h"

namespace prism {
namespace semantic_detail {
namespace {
template <typename T>
bool ResolveConstant(
    std::string_view name, PrimitiveType type, DefaultValue& value) {
  const auto number{FindNumericConstant<T>(name)};
  if (!number) return false;

  if constexpr (std::is_integral_v<T> && !std::is_same_v<T, bool>) {
    const auto range{GetIntegerRange<T>(type)};
    if (*number < range.lowest || *number > range.highest) return false;
  }

  value = *number;
  return true;
}

bool ResolvePrimitiveConstant(
    std::string_view name, PrimitiveType type, DefaultValue& value) {
  if (IsSignedInteger(type)) {
    return ResolveConstant<std::int64_t>(name, type, value);
  }

  if (IsUnsignedInteger(type)) {
    return ResolveConstant<std::uint64_t>(name, type, value);
  }

  if (type == PrimitiveType::kF32) {
    return ResolveConstant<float>(name, type, value);
  }

  if (type == PrimitiveType::kF64) {
    return ResolveConstant<double>(name, type, value);
  }

  return ResolveConstant<bool>(name, type, value);
}

enum class LiteralKind {
  kBool,
  kInteger,
  kFloatingPoint,
};

LiteralKind GetLiteralKind(std::string_view text) {
  if (spelling::IsBooleanLiteral(text)) return LiteralKind::kBool;

  // In hexadecimal, e and E are digits rather than exponent markers.
  if (text.starts_with('-')) text.remove_prefix(1);
  if (spelling::HasHexPrefix(text)) return LiteralKind::kInteger;

  if (text.find_first_of(".eE") != std::string_view::npos) {
    return LiteralKind::kFloatingPoint;
  }

  return LiteralKind::kInteger;
}

bool ParseBool(std::string_view text, PrimitiveType type, DefaultValue& value) {
  if (type != PrimitiveType::kBool) return false;
  value = text == spelling::kTrue;
  return true;
}

bool ConvertInteger(
    std::uint64_t magnitude, bool negative, PrimitiveType type,
    DefaultValue& value) {
  const bool fits{
      negative ? CanRepresentNegativeInteger(type, magnitude)
               : CanRepresentInteger(type, magnitude)};
  if (!fits) return false;

  if (IsSignedInteger(type)) {
    // The magnitude of INT64_MIN is one greater than INT64_MAX.
    // Handle it before converting the magnitude to a signed integer.
    constexpr auto kInt64MinMagnitude{
        std::uint64_t{1} << std::numeric_limits<std::int64_t>::digits};
    if (negative && magnitude == kInt64MinMagnitude) {
      value = std::numeric_limits<std::int64_t>::min();
    } else {
      const auto integer{static_cast<std::int64_t>(magnitude)};
      value = negative ? -integer : integer;
    }
  } else if (IsUnsignedInteger(type)) {
    value = magnitude;
  } else if (type == PrimitiveType::kF32) {
    const auto number{static_cast<float>(magnitude)};
    value = negative ? -number : number;
  } else {
    const auto number{static_cast<double>(magnitude)};
    value = negative ? -number : number;
  }

  return true;
}

template <typename T>
bool ParseFloatingValue(std::string_view spelling, DefaultValue& value) {
  T number{};
  const auto end{spelling.data() + spelling.size()};
  const auto result{std::from_chars(spelling.data(), end, number)};
  if (result.ec != std::errc{} || result.ptr != end) return false;

  value = number;
  return true;
}

bool ParseFloating(
    std::string_view text, PrimitiveType type, DefaultValue& value) {
  if (type == PrimitiveType::kF32) {
    return ParseFloatingValue<float>(text, value);
  }

  if (type == PrimitiveType::kF64) {
    return ParseFloatingValue<double>(text, value);
  }

  return false;
}
}  // namespace

// from_chars must consume the entire token, so decimal points and exponents
// are rejected for integer-only contexts such as generic arguments.
bool ParseInteger(
    std::string_view spelling, PrimitiveType type, DefaultValue& value) {
  if (spelling.empty()) return false;
  const bool negative{spelling.front() == '-'};
  if (negative) spelling.remove_prefix(1);

  // Integer from_chars expects the digits alone, even for base 16.
  const bool hexadecimal{spelling::HasHexPrefix(spelling)};
  if (hexadecimal) spelling.remove_prefix(2);

  std::uint64_t magnitude{0};
  const auto end{spelling.data() + spelling.size()};
  const auto result{
      std::from_chars(spelling.data(), end, magnitude, hexadecimal ? 16 : 10)};
  if (result.ec != std::errc{} || result.ptr != end) return false;

  return ConvertInteger(magnitude, negative, type, value);
}

bool AnalyzeDefault(
    std::string_view spelling, PrimitiveType type, DefaultValue& value) {
  if (spelling.empty()) return true;

  if (ascii::IsIdentifierStart(spelling.front()) &&
      !spelling::IsBooleanLiteral(spelling)) {
    return ResolvePrimitiveConstant(spelling, type, value);
  }

  switch (GetLiteralKind(spelling)) {
    case LiteralKind::kBool:
      return ParseBool(spelling, type, value);
    case LiteralKind::kInteger:
      return ParseInteger(spelling, type, value);
    case LiteralKind::kFloatingPoint:
      return ParseFloating(spelling, type, value);
  }

  return false;
}

std::optional<PrimitiveValue> GetLiteral(const DefaultValue& value) {
  return std::visit(
      [](const auto& item) -> std::optional<PrimitiveValue> {
        if constexpr (std::is_constructible_v<PrimitiveValue, decltype(item)>) {
          return PrimitiveValue{item};
        }

        return std::nullopt;
      },
      value);
}
}  // namespace semantic_detail
}  // namespace prism
