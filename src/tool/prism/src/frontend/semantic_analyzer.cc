#include "prism/frontend/semantic_analyzer.h"

namespace prism {
namespace {
bool ResolvePrimitive(StringView spelling, PrimitiveType& type) {
  struct Entry { const char* spelling; PrimitiveType type; };
  constexpr Entry types[]{
      {"bool", PrimitiveType::kBool}, {"s8", PrimitiveType::kS8},
      {"s16", PrimitiveType::kS16}, {"s32", PrimitiveType::kS32},
      {"s64", PrimitiveType::kS64}, {"u8", PrimitiveType::kU8},
      {"u16", PrimitiveType::kU16}, {"u32", PrimitiveType::kU32},
      {"u64", PrimitiveType::kU64}, {"f32", PrimitiveType::kF32},
      {"f64", PrimitiveType::kF64}};
  for (const auto& entry : types) {
    if (spelling.Equals(entry.spelling)) {
      type = entry.type;
      return true;
    }
  }
  return false;
}
}  // namespace

bool SemanticAnalyzer::Analyze(const CompilationUnit& unit,
                               SemanticModel& model,
                               Vector<Diagnostic>& diagnostics) const {
  for (const auto& declaration : unit.structures) {
    PrimitiveType reserved_type{};
    if (ResolvePrimitive(declaration.name, reserved_type)) {
      diagnostics.PushLast({declaration.span, "reserved primitive type name"});
      model.structures.Clear();
      return false;
    }
    for (const auto& previous : model.structures) {
      if (previous.name.Equals(declaration.name)) {
        diagnostics.PushLast({declaration.span, "duplicate structure"});
        model.structures.Clear();
        return false;
      }
    }
    Structure structure{};
    structure.name = String{declaration.name};
    for (const auto& field : declaration.properties) {
      PrimitiveType type{};
      if (!ResolvePrimitive(field.type, type)) {
        diagnostics.PushLast({field.span, "unknown primitive type"});
        model.structures.Clear();
        return false;
      }
      if (ResolvePrimitive(field.name, reserved_type)) {
        diagnostics.PushLast({field.span, "reserved primitive type name"});
        model.structures.Clear();
        return false;
      }
      for (const auto& previous : structure.properties) {
        if (previous.name.Equals(field.name)) {
          diagnostics.PushLast({field.span, "duplicate property"});
          model.structures.Clear();
          return false;
        }
      }
      structure.properties.PushLast({String{field.name}, type});
    }
    model.structures.PushLast(static_cast<Structure&&>(structure));
  }
  return true;
}
}  // namespace prism
