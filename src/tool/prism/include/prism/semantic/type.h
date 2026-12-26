// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_TYPE_H_
#define PRISM_SEMANTIC_TYPE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstdint>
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
bool CanImplicitlyConvert(PrimitiveType from, PrimitiveType to);
bool CanRepresentInteger(PrimitiveType type, std::uint64_t value);
bool CanRepresentNegativeInteger(PrimitiveType type, std::uint64_t magnitude);
}  // namespace prism

#endif  // PRISM_SEMANTIC_TYPE_H_
