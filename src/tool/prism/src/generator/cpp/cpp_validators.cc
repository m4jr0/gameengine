// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "cpp_detail.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cstdint>
#include <limits>
#include <ostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
namespace cpp_detail {
namespace {
template <typename T>
bool NeedsFinite(const NumericConstraints<T>& bounds) {
  return bounds.finite;
}

bool NeedsFinite(const auto&) { return false; }

// Avoid tautological integer comparisons such as an unsigned value >= 0.
// Test representability in the original property width, before C++ promotion.
template <typename T>
bool IsDomainLimit(PrimitiveType type, T value, bool minimum) {
  if constexpr (std::is_floating_point_v<T>) {
    return false;
  } else {
    constexpr auto kAllBits{std::numeric_limits<std::uint64_t>::max()};
    const auto maximum{kAllBits >> (64 - GetPrecision(type))};
    if constexpr (std::is_unsigned_v<T>) {
      return value == (minimum ? 0 : maximum);
    } else {
      const auto upper{static_cast<T>(maximum)};
      return value == (minimum ? -upper - 1 : upper);
    }
  }
}

template <typename T>
void WriteCondition(
    const NumericConstraints<T>& bounds, const Property& field,
    const CppBindings& bindings, std::ostream& out) {
  const auto type{std::get<PrimitiveType>(field.type)};
  bool first{true};
  if (bounds.finite) {
    out << (bindings.comet_reflection ? "::comet::math::IsFinite("
                                      : "::std::isfinite(")
        << "value." << field.name << ')';
    first = false;
  }

  const auto compare{[&](T bound, bool minimum) {
    if (IsDomainLimit(type, bound, minimum)) return;
    if (!first) out << " && ";
    out << "value." << field.name << (minimum ? " >= " : " <= ");
    WriteDefault(DefaultValue{bound}, bindings, out);
    first = false;
  }};

  if (bounds.minimum) compare(*bounds.minimum, true);
  if (bounds.maximum) compare(*bounds.maximum, false);
}

void WriteCondition(
    const LengthConstraints& length, const Property&, const CppBindings& bindings,
    std::ostream& out) {
  if (length.nonempty) out << "size != 0";
  if (length.max_length &&
      *length.max_length != std::numeric_limits<std::uint64_t>::max()) {
    if (length.nonempty) out << " && ";
    out << "size <= ";
    WriteDefault(DefaultValue{*length.max_length}, bindings, out);
  }
}

void WriteFieldCheck(
    const Property& field, const CppBindings& bindings,
    const std::string& record, std::ostream& output) {
  if (std::holds_alternative<std::monostate>(field.constraints)) return;
  std::ostringstream condition{};
  std::visit(
      [&](const auto& rules) {
        if constexpr (requires {
                        WriteCondition(rules, field, bindings, condition);
                      }) {
          WriteCondition(rules, field, bindings, condition);
        }
      },
      field.constraints);

  if (condition.view().empty()) return;
  output << "  if (";
  if (std::holds_alternative<LengthConstraints>(field.constraints)) {
    const auto& type{std::get<DeclaredType>(field.type)};
    const auto& binding{bindings.native_types.at(QualifiedName(type))};
    output << "const auto size{value." << field.name << '.'
           << binding.length_method << "()}; ";
  }
  output << "!(" << condition.view() << ")) {\n"
         << "    if (invalid_property) *invalid_property = \"" << record << '.'
         << field.name << "\";\n    return false;\n  }\n";
}

// Only bindings explicitly declaring sequence semantics can be traversed.
// A sized native type might be text or another opaque value.
void WriteNestedCheck(
    const Property& field, const CppBindings& bindings, std::ostream& output) {
  const auto* record{std::get_if<DeclaredType>(&field.type)};
  std::size_t depth{0};
  while (record && record->is_external) {
    const auto& binding{bindings.native_types.at(QualifiedName(*record))};
    if (!binding.sequence || record->type_arguments.empty()) return;
    record = std::get_if<DeclaredType>(&record->type_arguments[0].type);
    ++depth;
  }

  if (!record) return;
  std::string expression{"value." + field.name};
  std::string indent{"  "};
  for (std::size_t i{0}; i < depth; ++i) {
    const auto item{"item" + std::to_string(i)};
    output << indent << "for (const auto& " << item << " : " << expression
           << ") {\n";
    expression = item;
    indent += "  ";
  }

  output << indent << "if (!::";
  for (const auto& segment : record->namespace_segments)
    output << segment << "::";
  output << "ValidatePrism(" << expression
         << ", invalid_property)) return false;\n";
  while (indent.size() > 2) {
    indent.resize(indent.size() - 2);
    output << indent << "}\n";
  }
}
}  // namespace

void WriteValidationIncludes(
    const SemanticModel& model, const CppBindings& bindings,
    std::ostream& output) {
  for (const auto& structure : model.structures) {
    for (const auto& field : structure.properties) {
      if (std::visit(
              [](const auto& rules) { return NeedsFinite(rules); },
              field.constraints)) {
        output
            << (bindings.comet_reflection
                    ? "#include \"comet/core/math/math_scalar.h\"\n\n"
                    : "#include <cmath>\n\n");
        return;
      }
    }
  }
}

void WriteValidators(
    const SemanticModel& model, const CppBindings& bindings,
    std::ostream& output) {
  std::string prefix{};
  for (const auto& segment : model.namespace_segments) prefix += segment + '.';

  for (const auto& structure : model.structures) {
    const auto record{prefix + structure.name};
    output << "\n[[nodiscard]] inline bool ValidatePrism(\n"
           << "    [[maybe_unused]] const " << structure.name
           << "& value, const char** invalid_property = nullptr) {\n";
    for (const auto& field : structure.properties) {
      WriteFieldCheck(field, bindings, record, output);
      WriteNestedCheck(field, bindings, output);
    }

    output << "  if (invalid_property) *invalid_property = nullptr;\n"
           << "  return true;\n}\n";
  }
}
}  // namespace cpp_detail
}  // namespace prism
