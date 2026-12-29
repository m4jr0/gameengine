// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_TYPE_H_
#define PRISM_SEMANTIC_TYPE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstdint>
#include <limits>
#include <string_view>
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

struct PrimitiveEntry {
  const char* spelling;
  PrimitiveType type;
};

inline constexpr PrimitiveEntry kPrimitiveTypes[]{
    {.spelling = "bool", .type = PrimitiveType::kBool},
    {.spelling = "s8", .type = PrimitiveType::kS8},
    {.spelling = "s16", .type = PrimitiveType::kS16},
    {.spelling = "s32", .type = PrimitiveType::kS32},
    {.spelling = "s64", .type = PrimitiveType::kS64},
    {.spelling = "u8", .type = PrimitiveType::kU8},
    {.spelling = "u16", .type = PrimitiveType::kU16},
    {.spelling = "u32", .type = PrimitiveType::kU32},
    {.spelling = "u64", .type = PrimitiveType::kU64},
    {.spelling = "f32", .type = PrimitiveType::kF32},
    {.spelling = "f64", .type = PrimitiveType::kF64},
};

[[nodiscard]] std::string_view PrimitiveName(PrimitiveType type);
bool ResolvePrimitive(std::string_view spelling, PrimitiveType& type);

bool IsSignedInteger(PrimitiveType type);
bool IsUnsignedInteger(PrimitiveType type);
bool IsFloatingPoint(PrimitiveType type);
bool IsNumericType(PrimitiveType type);

// Number of value bits, excluding the sign for signed integers.
[[nodiscard]] int GetPrecision(PrimitiveType type);

template <typename T>
struct IntegerRange {
  T lowest{};
  T highest{};
};

// T stores the bounds. The declared Prism type determines the range.
// For a u8 property, T is std::uint64_t but the valid range is still [0, 255].
template <typename T>
[[nodiscard]] IntegerRange<T> GetIntegerRange(PrimitiveType type) {
  constexpr auto kAllBits{std::numeric_limits<std::uint64_t>::max()};
  constexpr auto kWidth{std::numeric_limits<std::uint64_t>::digits};

  const auto precision{GetPrecision(type)};
  if (precision == 0) return {};

  // Keep the low value bits. Signed precision excludes the sign bit.
  // u8: 1111 1111 = 255      s8: 0111 1111 = 127
  // u64 keeps all 64 bits, so the shift is zero.
  const auto highest{static_cast<T>(kAllBits >> (kWidth - precision))};

  if constexpr (std::numeric_limits<T>::is_signed) {
    // s8: 1000 0000 = -128. Subtracting from -1 also works for s64.
    return {static_cast<T>(-1 - highest), highest};
  } else {
    return {T{0}, highest};
  }
}

bool CanImplicitlyConvert(PrimitiveType from, PrimitiveType to);
bool CanRepresentInteger(PrimitiveType type, std::uint64_t value);
bool CanRepresentNegativeInteger(PrimitiveType type, std::uint64_t magnitude);
}  // namespace prism

#endif  // PRISM_SEMANTIC_TYPE_H_
