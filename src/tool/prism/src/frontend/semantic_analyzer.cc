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
      if (previous.name == declaration.name) {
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
        diagnostics.push_back({
            .span = field.span,
            .message = "unknown primitive type",
        });

        model = {};
        return false;
      }

      if (ResolvePrimitive(field.name, reserved_type)) {
        diagnostics.push_back({
            .span = field.span,
            .message = "reserved primitive type name",
        });

        model = {};
        return false;
      }

      for (const auto& previous : structure.properties) {
        if (previous.name == field.name) {
          diagnostics.push_back({
              .span = field.span,
              .message = "duplicate property",
          });

          model = {};
          return false;
        }
      }

      structure.properties.push_back({
          .name = std::string{field.name},
          .type = type,
      });
    }

    model.structures.push_back(std::move(structure));
  }
  return true;
}
}  // namespace prism
