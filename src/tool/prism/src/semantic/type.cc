// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <bit>
#include <limits>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/type.h"

namespace prism {
namespace {
struct Entry {
  const char* spelling;
  PrimitiveType type;
};

constexpr Entry kPrimitiveTypes[]{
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

int GetPrecision(PrimitiveType type) {
  switch (type) {
    case PrimitiveType::kS8:
      return 7;
    case PrimitiveType::kS16:
      return 15;
    case PrimitiveType::kS32:
      return 31;
    case PrimitiveType::kS64:
      return 63;
    case PrimitiveType::kU8:
      return 8;
    case PrimitiveType::kU16:
      return 16;
    case PrimitiveType::kU32:
      return 32;
    case PrimitiveType::kU64:
      return 64;
    case PrimitiveType::kF32:
      return std::numeric_limits<float>::digits;
    case PrimitiveType::kF64:
      return std::numeric_limits<double>::digits;
    case PrimitiveType::kBool:
      return 0;
  }

  return 0;
}

bool IsExactlyRepresentable(PrimitiveType type, std::uint64_t value) {
  if (value == 0) return true;
  return static_cast<int>(std::bit_width(value)) - std::countr_zero(value) <=
         GetPrecision(type);
}
}  // namespace

std::string_view PrimitiveName(PrimitiveType type) {
  for (const auto& entry : kPrimitiveTypes) {
    if (type == entry.type) return entry.spelling;
  }

  return {};
}

bool ResolvePrimitive(std::string_view spelling, PrimitiveType& type) {
  for (const auto& entry : kPrimitiveTypes) {
    if (spelling == entry.spelling) {
      type = entry.type;
      return true;
    }
  }

  return false;
}

bool IsSignedInteger(PrimitiveType type) {
  return type == PrimitiveType::kS8 || type == PrimitiveType::kS16 ||
         type == PrimitiveType::kS32 || type == PrimitiveType::kS64;
}

bool IsUnsignedInteger(PrimitiveType type) {
  return type == PrimitiveType::kU8 || type == PrimitiveType::kU16 ||
         type == PrimitiveType::kU32 || type == PrimitiveType::kU64;
}

bool IsFloatingPoint(PrimitiveType type) {
  return type == PrimitiveType::kF32 || type == PrimitiveType::kF64;
}

bool IsNumericType(PrimitiveType type) {
  return IsSignedInteger(type) || IsUnsignedInteger(type) ||
         IsFloatingPoint(type);
}

bool CanImplicitlyConvert(PrimitiveType from, PrimitiveType to) {
  if (from == to) return true;
  if (!IsNumericType(from) || !IsNumericType(to)) return false;

  if (IsFloatingPoint(from)) {
    return from == PrimitiveType::kF32 && to == PrimitiveType::kF64;
  }

  if (IsSignedInteger(from) && IsUnsignedInteger(to)) return false;
  return GetPrecision(from) <= GetPrecision(to);
}

bool CanRepresentInteger(PrimitiveType type, std::uint64_t value) {
  if (IsFloatingPoint(type)) return IsExactlyRepresentable(type, value);
  if (!IsNumericType(type)) return false;
  const auto bits{GetPrecision(type)};
  return bits == 64 || value < (std::uint64_t{1} << bits);
}

bool CanRepresentNegativeInteger(PrimitiveType type, std::uint64_t magnitude) {
  if (IsFloatingPoint(type)) return IsExactlyRepresentable(type, magnitude);
  if (!IsSignedInteger(type)) return false;
  return magnitude <= (std::uint64_t{1} << GetPrecision(type));
}
}  // namespace prism
