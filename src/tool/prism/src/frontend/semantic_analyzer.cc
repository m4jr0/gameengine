// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <charconv>
#include <cstdint>
#include <limits>
#include <string>
#include <system_error>
#include <string_view>
#include <utility>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/semantic_analyzer.h"

namespace prism {
namespace {
bool IsReservedName(std::string_view name) {
  PrimitiveType type{};
  return ResolvePrimitive(name, type);
}

template <typename Records>
bool ContainsName(const Records& records, std::string_view name) {
  for (const auto& record : records) {
    if (record.name == name) return true;
  }

  return false;
}

bool ReportError(std::vector<Diagnostic>& diagnostics, SourceSpan span,
                 const char* message) {
  diagnostics.push_back({.span = span, .message = message});
  return false;
}

enum class LiteralKind {
  kBool,
  kInteger,
  kFloatingPoint,
};

LiteralKind GetLiteralKind(std::string_view spelling) {
  if (spelling == "true" || spelling == "false") return LiteralKind::kBool;
  if (spelling.find_first_of(".eE") != std::string_view::npos)
    return LiteralKind::kFloatingPoint;
  return LiteralKind::kInteger;
}

bool ParseBool(std::string_view spelling, DefaultValue& value) {
  if (spelling != "true" && spelling != "false") return false;
  value = spelling == "true";
  return true;
}

template <typename T>
bool ParseNumber(std::string_view spelling, T& value) {
  const auto end{spelling.data() + spelling.size()};
  const auto result{std::from_chars(spelling.data(), end, value)};
  return result.ec == std::errc{} && result.ptr == end;
}

bool ConvertInteger(std::uint64_t magnitude, bool negative,
                    PrimitiveType type, DefaultValue& value) {
  if (negative ? !CanRepresentNegativeInteger(type, magnitude)
               : !CanRepresentInteger(type, magnitude)) return false;

  if (IsSignedInteger(type)) {
    if (negative && magnitude == (std::uint64_t{1} << 63)) {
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

bool ParseInteger(std::string_view spelling, PrimitiveType type,
                  DefaultValue& value) {
  const bool negative{spelling.front() == '-'};
  if (negative) spelling.remove_prefix(1);
  std::uint64_t magnitude{};
  if (!ParseNumber(spelling, magnitude)) return false;
  return ConvertInteger(magnitude, negative, type, value);
}

template <typename T>
bool ParseFloating(std::string_view spelling, DefaultValue& value) {
  T number{};
  if (!ParseNumber(spelling, number)) return false;
  value = number;
  return true;
}

bool AnalyzeDefault(std::string_view spelling, PrimitiveType type,
                    DefaultValue& value) {
  if (spelling.empty()) return true;

  switch (GetLiteralKind(spelling)) {
    case LiteralKind::kBool:
      return type == PrimitiveType::kBool && ParseBool(spelling, value);
    case LiteralKind::kInteger:
      return ParseInteger(spelling, type, value);
    case LiteralKind::kFloatingPoint:
      if (type == PrimitiveType::kF32)
        return ParseFloating<float>(spelling, value);
      if (type == PrimitiveType::kF64)
        return ParseFloating<double>(spelling, value);
      return false;
  }

  return false;
}

bool AnalyzeProperty(const PropertyDeclaration& field, Structure& structure,
                     std::vector<Diagnostic>& diagnostics) {
  PrimitiveType type{};
  if (!ResolvePrimitive(field.type, type)) {
    return ReportError(diagnostics, field.span, "unknown primitive type");
  }

  if (IsReservedName(field.name)) {
    return ReportError(diagnostics, field.span, "reserved primitive type name");
  }

  if (ContainsName(structure.properties, field.name)) {
    return ReportError(diagnostics, field.span, "duplicate property");
  }

  DefaultValue value{};
  if (!AnalyzeDefault(field.default_value, type, value)) {
    return ReportError(diagnostics, field.default_span,
                       "invalid or out-of-range default value");
  }

  structure.properties.push_back(
      {.name = std::string{field.name}, .type = type, .default_value = value});
  return true;
}

bool AnalyzeStructure(const StructureDeclaration& declaration,
                      SemanticModel& model,
                      std::vector<Diagnostic>& diagnostics) {
  if (IsReservedName(declaration.name)) {
    return ReportError(diagnostics, declaration.span,
                       "reserved primitive type name");
  }

  if (ContainsName(model.structures, declaration.name)) {
    return ReportError(diagnostics, declaration.span, "duplicate structure");
  }

  Structure structure{};
  structure.name = std::string{declaration.name};

  for (const auto& field : declaration.properties) {
    if (!AnalyzeProperty(field, structure, diagnostics)) return false;
  }

  model.structures.push_back(std::move(structure));
  return true;
}

void AnalyzeNamespace(const CompilationUnit& unit, SemanticModel& model) {
  for (const auto& segment : unit.namespace_segments) {
    model.namespace_segments.emplace_back(segment);
  }
}

bool AnalyzeStructures(const CompilationUnit& unit, SemanticModel& model,
                       std::vector<Diagnostic>& diagnostics) {
  for (const auto& declaration : unit.structures) {
    if (!AnalyzeStructure(declaration, model, diagnostics)) return false;
  }

  return true;
}
}  // namespace

bool SemanticAnalyzer::Analyze(const CompilationUnit& unit,
                               SemanticModel& model,
                               std::vector<Diagnostic>& diagnostics) const {
  SemanticModel analyzed{};
  AnalyzeNamespace(unit, analyzed);

  if (!AnalyzeStructures(unit, analyzed, diagnostics)) {
    model = {};
    return false;
  }

  model = std::move(analyzed);
  return true;
}
}  // namespace prism
