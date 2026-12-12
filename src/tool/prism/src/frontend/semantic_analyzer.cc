// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <string_view>
#include <utility>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/semantic_analyzer.h"

namespace prism {
namespace {
bool ResolvePrimitive(std::string_view spelling, PrimitiveType& type) {
  struct Entry {
    const char* spelling;
    PrimitiveType type;
  };

  constexpr Entry types[]{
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

  for (const auto& entry : types) {
    if (spelling == entry.spelling) {
      type = entry.type;
      return true;
    }
  }

  return false;
}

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

  structure.properties.push_back(
      {.name = std::string{field.name}, .type = type});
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
