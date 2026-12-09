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
  struct Entry { const char* spelling; PrimitiveType type; };
  constexpr Entry types[]{
      {"bool", PrimitiveType::kBool}, {"s8", PrimitiveType::kS8},
      {"s16", PrimitiveType::kS16}, {"s32", PrimitiveType::kS32},
      {"s64", PrimitiveType::kS64}, {"u8", PrimitiveType::kU8},
      {"u16", PrimitiveType::kU16}, {"u32", PrimitiveType::kU32},
      {"u64", PrimitiveType::kU64}, {"f32", PrimitiveType::kF32},
      {"f64", PrimitiveType::kF64}};
  for (const auto& entry : types) {
    if ((spelling == entry.spelling)) {
      type = entry.type;
      return true;
    }
  }
  return false;
}
}  // namespace

bool SemanticAnalyzer::Analyze(const CompilationUnit& unit,
                               SemanticModel& model,
                               std::vector<Diagnostic>& diagnostics) const {
  for (const auto& segment : unit.namespace_segments) {
    model.namespace_segments.emplace_back(segment);
  }
  for (const auto& declaration : unit.structures) {
    PrimitiveType reserved_type{};
    if (ResolvePrimitive(declaration.name, reserved_type)) {
      diagnostics.push_back({declaration.span, "reserved primitive type name"});
      model = {};
      return false;
    }
    for (const auto& previous : model.structures) {
      if ((previous.name == declaration.name)) {
        diagnostics.push_back({declaration.span, "duplicate structure"});
        model = {};
        return false;
      }
    }
    Structure structure{};
    structure.name = std::string{declaration.name};
    for (const auto& field : declaration.properties) {
      PrimitiveType type{};
      if (!ResolvePrimitive(field.type, type)) {
        diagnostics.push_back({field.span, "unknown primitive type"});
        model = {};
        return false;
      }
      if (ResolvePrimitive(field.name, reserved_type)) {
        diagnostics.push_back({field.span, "reserved primitive type name"});
        model = {};
        return false;
      }
      for (const auto& previous : structure.properties) {
        if ((previous.name == field.name)) {
          diagnostics.push_back({field.span, "duplicate property"});
          model = {};
          return false;
        }
      }
      structure.properties.push_back({std::string{field.name}, type});
    }
    model.structures.push_back(std::move(structure));
  }
  return true;
}
}  // namespace prism
