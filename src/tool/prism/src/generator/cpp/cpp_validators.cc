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
#include <string_view>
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
    const auto range{GetIntegerRange<T>(type)};
    return value == (minimum ? range.lowest : range.highest);
  }
}

struct FieldCheck {
  const Property& field;
  const CppBindings& bindings;
  const std::string& record;
  std::ostream& out;
  std::string component{};

  void WriteFailure(const ConstraintMessage& message) const {
    out << "    return context.";

    if (message.text.empty()) {
      out << "Fail(";
    } else {
      out << "FailWithMessage(";
      WriteString(out, message.text);
      out << ", ";
      WriteString(out, message.key);
      out << ", ";
    }

    out << '"' << record << '.' << field.name
        << "\", ::prism::ValidationRule::";
  }

  void Emit(
      const std::string& condition, const char* rule, const std::string& actual,
      const ConstraintMessage& message, const std::string& bound = {}) const {
    out << "  if (!(" << condition << "))"
        << (component.empty() ? "\n" : " {\n");

    if (!component.empty()) {
      out << "    if (context.diagnostic) context.diagnostic->Prepend(\""
          << component << "\");\n";
    }

    WriteFailure(message);

    out << rule << ", " << actual;
    if (!bound.empty()) out << ", " << bound;
    out << ");\n";
    if (!component.empty()) out << "  }\n";
  }

  template <typename T>
  std::string Literal(T value) const {
    std::ostringstream text{};
    WriteDefault(DefaultValue{value}, bindings, text);
    return text.str();
  }

  template <typename T>
  void operator()(const NumericConstraints<T>& bounds) const {
    if (const auto* type{std::get_if<PrimitiveType>(&field.type)}) {
      WriteNumber(bounds, *type);
      return;
    }

    const auto& components{*std::get<DeclaredType>(field.type).components};

    for (const auto& member : components.names) {
      FieldCheck{field, bindings, record, out, "." + member}.WriteNumber(
          bounds, components.type);
    }
  }

  template <typename T>
  void WriteNumber(
      const NumericConstraints<T>& bounds, PrimitiveType type) const {
    const auto value{"value." + field.name + component};

    if (bounds.finite) {
      const auto* finite{
          bindings.comet_reflection ? "::comet::math::IsFinite("
                                    : "::std::isfinite("};
      Emit(finite + value + ")", "Finite", value, bounds.finite_message);
    }

    // Negate positive comparisons so NaN fails even a one-sided bound.
    if (bounds.minimum &&
        (bounds.exclusive_min || !IsDomainLimit(type, *bounds.minimum, true))) {
      const auto bound{Literal(*bounds.minimum)};

      Emit(
          value + (bounds.exclusive_min ? " > " : " >= ") + bound,
          bounds.exclusive_min ? "ExclusiveMinimum" : "Minimum", value,
          bounds.minimum_message, bound);
    }

    if (bounds.maximum && (bounds.exclusive_max ||
                           !IsDomainLimit(type, *bounds.maximum, false))) {
      const auto bound{Literal(*bounds.maximum)};

      Emit(
          value + (bounds.exclusive_max ? " < " : " <= ") + bound,
          bounds.exclusive_max ? "ExclusiveMaximum" : "Maximum", value,
          bounds.maximum_message, bound);
    }
  }

  void operator()(const LengthConstraints& length) const {
    const bool limited{
        length.max_length &&
        *length.max_length != std::numeric_limits<std::uint64_t>::max()};

    if (!limited && !length.nonempty) return;

    const auto& type{std::get<DeclaredType>(field.type)};
    const auto& binding{bindings.native_types.at(QualifiedName(type))};
    const auto size{"size_" + field.name};

    out << "  const auto " << size << "{value." << field.name << '.'
        << binding.length_method << "()};\n";

    if (length.nonempty) {
      Emit(size + " != 0", "Nonempty", size, length.nonempty_message);
    }

    if (limited) {
      const auto bound{Literal(*length.max_length)};

      Emit(
          size + " <= " + bound, "MaxLength", size, length.max_length_message,
          bound);
    }
  }

  std::string RelationOperand(const PropertyRelation& relation) const {
    if (relation.ChecksPresence()) {
      const auto& alias{field.authoring.alias};
      return "has_key(\"" + (alias.empty() ? field.name : alias) + "\")";
    }

    const auto value{"value." + field.name};
    if (!relation.ChecksLength()) return value;

    const auto& type{std::get<DeclaredType>(field.type)};
    const auto& binding{bindings.native_types.at(QualifiedName(type))};
    return value + "." + binding.length_method + "()";
  }

  void WriteRelation(const PropertyRelation& relation) const {
    const auto value{RelationOperand(relation)};
    const auto other{"value." + relation.other};

    out << "  if (";

    if (relation.IsConditional()) {
      out << other << " == ";

      if (!relation.enum_member.empty()) {
        out << "decltype(" << other << ")::" << relation.enum_member;
      } else {
        out << std::visit(
            [&](auto trigger) { return Literal(trigger); }, relation.trigger);
      }

      out << " && !::prism::SatisfiesConditionalRule(::prism::ValidationRule::"
          << relation.kind->cpp_name << ", " << value << ')';
    } else {
      out << "!::prism::SatisfiesComparisonRule(::prism::ValidationRule::"
          << relation.kind->cpp_name << ", " << value << ", " << other << ')';
    }

    out << ")\n";

    WriteFailure(relation.message);

    out << relation.kind->cpp_name << ", "
        << (relation.ChecksPresence() ? "false" : value) << ", " << other
        << ", \"" << relation.other << "\");\n";
  }

  void operator()(std::monostate) const {}
};

// Presence is available to authoring readers, never to a cooked record.
// Emit a separate check only for records that actually use @required_if.
void WritePresenceChecks(
    const Structure& structure, const CppBindings& bindings,
    const std::string& record, std::ostream& output) {
  bool started{false};

  for (const auto& field : structure.properties) {
    for (const auto& relation : field.relations) {
      if (!relation.ChecksPresence()) continue;

      if (!started) {
        output << "\ntemplate <typename HasKey>\n"
               << "[[nodiscard]] inline bool ValidatePrismRequiredIf(\n"
               << "    const " << structure.name
               << "& value, HasKey&& has_key, ::prism::ValidationContext "
                  "context) {\n";

        started = true;
      }

      FieldCheck{
          .field = field,
          .bindings = bindings,
          .record = record,
          .out = output,
      }
          .WriteRelation(relation);
    }
  }

  if (started) output << "  return true;\n}\n";
}

// Only bindings explicitly declaring sequence semantics can be traversed.
// A sized native type might be text or another opaque value.
void WriteNestedCheck(
    const Property& field, const CppBindings& bindings,
    const std::string& owner, std::ostream& output) {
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

    output << indent << "for (::std::size_t index" << i << "{0}; const auto& "
           << item << " : " << expression << ") {\n";

    expression = item;
    indent += "  ";
  }

  output << indent << "if (!::";

  for (const auto& segment : record->namespace_segments) {
    output << segment << "::";
  }

  output << "ValidatePrism(" << expression
         << (record->enumeration ? "" : ", context") << ")) {\n";

  if (depth || !record->enumeration) {
    output << indent << "  if (context.diagnostic) {\n";

    for (auto i{depth}; i > 0; --i) {
      output << indent << "    context.diagnostic->PrependIndex(index" << i - 1
             << ");\n";
    }

    if (!record->enumeration) {
      output << indent << "    context.diagnostic->Prepend(\"." << field.name
             << "\");\n";
    }

    output << indent << "  }\n";
  }

  if (record->enumeration) {
    output << indent << "  return context.Fail(\"" << owner << '.' << field.name
           << "\", ::prism::ValidationRule::EnumMember, " << expression
           << ");\n";
  } else {
    output << indent << "  return false;\n";
  }

  output << indent << "}\n";

  while (depth) {
    output << indent << "++index" << --depth << ";\n";
    indent.resize(indent.size() - 2);
    output << indent << "}\n";
  }
}
}  // namespace

void WriteValidationIncludes(
    const SemanticModel& model, const CppBindings& bindings,
    std::ostream& output) {
  if (!model.structures.empty()) {
    output << "#include \"prism/validation.h\"\n\n";
  }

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

  for (const auto& segment : model.namespace_segments) {
    prefix += segment + '.';
  }

  for (const auto& structure : model.structures) {
    const auto record{prefix + structure.name};

    WritePresenceChecks(structure, bindings, record, output);

    output
        << "\n[[nodiscard]] inline bool ValidatePrism(\n"
        << "    [[maybe_unused]] const " << structure.name
        << "& value, [[maybe_unused]] ::prism::ValidationContext context) {\n";

    for (const auto& field : structure.properties) {
      std::visit(
          FieldCheck{field, bindings, record, output}, field.constraints);

      WriteNestedCheck(field, bindings, record, output);
    }

    for (const auto& field : structure.properties) {
      for (const auto& relation : field.relations) {
        if (relation.ChecksPresence()) continue;
        FieldCheck{
            .field = field,
            .bindings = bindings,
            .record = record,
            .out = output,
        }
            .WriteRelation(relation);
      }
    }

    output << "  return true;\n}\n"
           << "\n[[nodiscard]] inline bool ValidatePrism(\n"
           << "    const " << structure.name
           << "& value, const char** invalid_property = nullptr,\n"
           << "    ::prism::ValidationDiagnostic* diagnostic = nullptr) {\n"
           << "  if (invalid_property) *invalid_property = nullptr;\n"
           << "  if (diagnostic) diagnostic->Clear();\n"
           << "  const bool valid{ValidatePrism(value, "
              "::prism::ValidationContext{invalid_property, diagnostic})};\n"
           << "  if (!valid && diagnostic) diagnostic->Prepend(\"" << record
           << "\");\n"
           << "  return valid;\n}\n"
           << "\n[[nodiscard]] inline bool ValidatePrism(\n"
           << "    const " << structure.name
           << "& value, ::prism::ValidationDiagnostic& diagnostic) {\n"
           << "  return ValidatePrism(value, nullptr, &diagnostic);\n}\n";
  }
}
}  // namespace cpp_detail
}  // namespace prism
