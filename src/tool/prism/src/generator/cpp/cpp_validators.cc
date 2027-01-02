// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "cpp_validators.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "cpp_names.h"
#include "cpp_writer.h"
#include "prism/concatenate.h"

namespace prism {
namespace cpp_detail {
namespace {
template <typename T>
bool NeedsFinite(const NumericConstraints<T>& bounds) {
  return bounds.finite;
}

bool NeedsFinite(const auto&) { return false; }

enum class Bound { Minimum, Maximum };

// An inclusive bound at the integer type's limit is always satisfied.
// Use the original Prism width here, before C++ promotes small integers.
template <typename T>
bool ShouldEmitBound(
    PrimitiveType type, Bound side, const std::optional<T>& bound,
    bool exclusive) {
  if (!bound) return false;
  if (exclusive) return true;

  if constexpr (std::is_floating_point_v<T>) {
    return true;
  } else {
    const auto range{GetIntegerRange<T>(type)};
    return *bound != (side == Bound::Minimum ? range.lowest : range.highest);
  }
}

// Diagnostics are assembled from the failing leaf back to the root.
void WriteIndices(
    std::size_t depth, std::string_view indent, std::ostream& output) {
  for (auto i{depth}; i > 0; --i) {
    output << indent << "    context.diagnostic->PrependIndex(index" << i - 1
           << ");\n";
  }
}

struct FieldCheck {
  const Property& field;
  const CppBindings& bindings;
  const std::string& record;
  std::ostream& out;
  const TypeReference& reference{field.type};
  std::size_t depth{0};
  std::string indent{"  "};
  std::string component{};

  std::string Expression() const {
    return depth == 0 ? Concatenate("value.", field.name)
                      : Concatenate("item", std::to_string(depth - 1));
  }

  std::string Local(std::string_view prefix) const {
    return depth == 0 ? Concatenate(prefix, "_", field.name)
                      : Concatenate(prefix, std::to_string(depth - 1));
  }

  void WriteFailure(
      const ConstraintMessage& message, std::string_view rule,
      std::string_view actual, std::string_view bound = {},
      std::string_view other = {}, std::string_view expected = {}) const {
    out << indent << "  return context.";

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
        << "\", ::prism::ValidationRule::" << rule << ", " << actual;
    if (!bound.empty()) out << ", " << bound;
    if (!other.empty()) out << ", \"" << other << '"';
    if (!expected.empty()) out << ", " << expected;
    out << ");\n";
  }

  void Emit(
      std::initializer_list<std::string_view> condition, std::string_view rule,
      std::string_view actual, const ConstraintMessage& message,
      std::string_view bound = {}) const {
    // Stream the parts directly instead of allocating a temporary condition.
    const bool path{depth != 0 || !component.empty()};
    out << indent << "if (!(";
    for (const auto part : condition) out << part;
    out << "))" << (path ? " {\n" : "\n");

    if (depth == 0 && !component.empty()) {
      out << indent
          << "  if (context.diagnostic) context.diagnostic->Prepend(\""
          << component << "\");\n";
    } else if (depth != 0) {
      out << indent << "  if (context.diagnostic) {\n";
      if (!component.empty()) {
        out << indent << "    context.diagnostic->Prepend(\"" << component
            << "\");\n";
      }
      WriteIndices(depth, indent, out);
      out << indent << "  }\n";
    }

    WriteFailure(message, rule, actual, bound);
    if (path) out << indent << "}\n";
  }

  template <typename T>
  std::string Literal(T value) const {
    std::ostringstream text{};
    WriteDefault(DefaultValue{value}, bindings, text);
    return text.str();
  }

  template <typename T>
  void operator()(const NumericConstraints<T>& bounds) const {
    if (const auto* type{std::get_if<PrimitiveType>(&reference.definition)}) {
      WriteNumber(bounds, *type);
      return;
    }

    const auto& components{
        *std::get<DeclaredType>(reference.definition).components};

    for (const auto& member : components.names) {
      FieldCheck{field,     bindings, record, out,
                 reference, depth,    indent, Concatenate(".", member)}
          .WriteNumber(bounds, components.type);
    }
  }

  template <typename T>
  void WriteNumber(
      const NumericConstraints<T>& bounds, PrimitiveType type) const {
    const auto value{Concatenate(Expression(), component)};

    if (bounds.finite) {
      const auto* finite{
          bindings.comet_reflection ? "::comet::math::IsFinite("
                                    : "::std::isfinite("};
      Emit({finite, value, ")"}, "Finite", value, bounds.finite_message);
    }

    // Negate positive comparisons so NaN fails even a one-sided bound.
    if (ShouldEmitBound(
            type, Bound::Minimum, bounds.minimum, bounds.exclusive_min)) {
      const auto bound{Literal(*bounds.minimum)};

      Emit(
          {value, bounds.exclusive_min ? " > " : " >= ", bound},
          bounds.exclusive_min ? "ExclusiveMinimum" : "Minimum", value,
          bounds.minimum_message, bound);
    }

    if (ShouldEmitBound(
            type, Bound::Maximum, bounds.maximum, bounds.exclusive_max)) {
      const auto bound{Literal(*bounds.maximum)};

      Emit(
          {value, bounds.exclusive_max ? " < " : " <= ", bound},
          bounds.exclusive_max ? "ExclusiveMaximum" : "Maximum", value,
          bounds.maximum_message, bound);
    }

    if (bounds.equal) {
      const auto expected{Literal(*bounds.equal)};
      Emit(
          {value, " == ", expected}, "Equal", value, bounds.equal_message,
          expected);
    }

    for (const auto& [excluded, message] : bounds.exclusions) {
      const auto literal{Literal(excluded)};
      Emit(
          {"::prism::SatisfiesNotEqual(", value, ", ", literal, ")"},
          "NotEqual", value, message, literal);
    }
  }

  const CppNativeBinding& Binding() const {
    const auto& type{std::get<DeclaredType>(reference.definition)};
    return bindings.native_types.at(QualifiedName(type));
  }

  void WriteLengthLimit(
      const std::optional<std::uint64_t>& limit, std::string_view actual,
      std::string_view rule, const ConstraintMessage& message) const {
    if (!limit || *limit == std::numeric_limits<std::uint64_t>::max()) return;
    const auto bound{Literal(*limit)};
    Emit({actual, " <= ", bound}, rule, actual, message, bound);
  }

  void operator()(const LengthConstraints& length) const {
    const auto& binding{Binding()};
    const auto value{Expression()};
    const bool measure{
        !binding.measure_method.empty() &&
        (length.max_length || length.max_length_bytes)};
    const auto metrics{Local("metrics")};
    if (measure) {
      out << indent << "const auto " << metrics << "{" << value << '.'
          << binding.measure_method << "()};\n";
      Emit({metrics, ".IsValid()"}, "InvalidMeasurement", "0", {});
      // Match the schema reader, which checks the encoded byte count first.
      WriteLengthLimit(
          length.max_length_bytes, Concatenate(metrics, ".bytes"),
          "MaxLengthBytes", length.max_length_bytes_message);
    }

    const bool limited{
        length.max_length &&
        *length.max_length != std::numeric_limits<std::uint64_t>::max()};
    if (limited || length.nonempty) {
      const auto size{Local("size")};
      out << indent << "const auto " << size << "{";
      if (measure) {
        out << metrics << ".length";
      } else {
        out << value << '.' << binding.length_method << "()";
      }
      out << "};\n";
      if (length.nonempty) {
        Emit({size, " != 0"}, "Nonempty", size, length.nonempty_message);
      }
      WriteLengthLimit(
          length.max_length, size, "MaxLength", length.max_length_message);
    }

    if (!length.max_length_bytes || !binding.serialized_elements) return;

    const auto bytes{Local("bytes")};
    out << indent << "::comet::usize " << bytes << "{0};\n";
    Emit(
        {"::comet::serialization::GetSerializedElementsSize(", value, ", ",
         bytes, ")"},
        "InvalidMeasurement", "0", {});
    WriteLengthLimit(
        length.max_length_bytes, bytes, "MaxLengthBytes",
        length.max_length_bytes_message);
  }

  std::string GenerateRelationOperand(const PropertyRelation& relation) const {
    if (relation.ChecksPresence()) {
      const auto& alias{field.authoring.alias};
      return Concatenate(
          "has_key(\"", alias.empty() ? field.name : alias, "\")");
    }

    if (relation.ChecksLength()) {
      return Concatenate(
          "value.", field.name, ".", Binding().length_method, "()");
    }

    return Concatenate("value.", field.name);
  }

  void WriteTrigger(
      const PrimitiveValue& value, std::string_view member,
      std::string_view other) const {
    if (!member.empty()) {
      out << "decltype(" << other << ")::" << member;
      return;
    }

    std::visit(
        [&](auto trigger) {
          WriteDefault(DefaultValue{trigger}, bindings, out);
        },
        value);
  }

  void WriteCondition(const PropertyCondition& condition) const {
    if (condition.kind == ConditionKind::Comparison) {
      const auto other{Concatenate("value.", condition.property)};
      out << other << (condition.negated ? " != " : " == ");
      WriteTrigger(condition.value, condition.enum_member, other);
      return;
    }

    const auto* separator{
        condition.kind == ConditionKind::All ? " && " : " || "};
    out << (condition.negated ? "!(" : "(");
    for (std::size_t i{0}; i < condition.operands.size(); ++i) {
      if (i != 0) out << separator;
      WriteCondition(condition.operands[i]);
    }
    out << ')';
  }

  void WriteGuard(const ConditionalRules& group, bool presence) const {
    out << indent << "if (";
    WriteCondition(group.condition);
    out << ") {\n";
    FieldCheck nested{field,     bindings, record,       out,
                      reference, depth,    indent + "  "};
    if (presence) {
      const auto& alias{field.authoring.alias};
      nested.Emit(
          {"has_key(\"", alias.empty() ? field.name : alias, "\")"},
          "RequiredIf", "false", *group.required);
    } else {
      std::visit(nested, group.constraints);
      for (const auto& relation : group.relations) {
        nested.WriteRelation(relation);
      }
    }
    out << indent << "}\n";
  }

  void WriteRelation(const PropertyRelation& relation) const {
    const auto value{GenerateRelationOperand(relation)};
    const auto other{Concatenate("value.", relation.other)};
    const auto rule{relation.kind->cpp_name};

    out << indent << "if (";

    if (relation.IsConditional()) {
      out << other << " == ";
      WriteTrigger(relation.trigger, relation.enum_member, other);
      if (relation.ChecksEquality()) {
        const auto expected{std::visit(
            [this](auto number) { return Literal(number); },
            relation.expected)};

        const auto* comparison{
            relation.kind->rule == ValidationRule::EqualIf ? " != " : " == "};

        out << " && " << value << comparison << expected << ")\n";

        WriteFailure(
            relation.message, rule, value, other, relation.other, expected);

        return;
      }

      out << " && !::prism::SatisfiesConditionalRule(";
    } else {
      out << "!::prism::SatisfiesComparisonRule(";
    }

    out << "::prism::ValidationRule::" << rule << ", " << value;
    if (!relation.IsConditional()) out << ", " << other;
    out << "))\n";

    // A failed presence check already tells us the key was absent.
    // Avoid calling has_key a second time just to report the failure.
    const std::string_view actual{
        relation.ChecksPresence() ? "false" : std::string_view{value}};
    WriteFailure(relation.message, rule, actual, other, relation.other);
  }

  void operator()(std::monostate) const {}
};

void WritePresenceHeader(const Structure& structure, std::ostream& output) {
  output
      << "\ntemplate <typename HasKey>\n"
      << "[[nodiscard]] inline bool ValidatePrismRequiredIf(\n"
      << "    const " << structure.name
      << "& value, HasKey&& has_key, ::prism::ValidationContext context) {\n";
}

// A record may need two different validation functions.
//
// The authoring reader supplies has_key for presence checks.
// Value checks also run on cooked records, AFTER defaults have erased which
// keys were supplied.
//
// Visit the same relations in each pass to keep their declaration order.
enum class RelationPass { Presence, Value };

void WriteRelations(
    const Structure& structure, const CppBindings& bindings,
    const std::string& record, RelationPass pass, std::ostream& output) {
  const bool presence{pass == RelationPass::Presence};
  bool opened{false};
  const auto ensure_header{[&]() {
    if (presence && !opened) {
      WritePresenceHeader(structure, output);
      opened = true;
    }
  }};

  for (const auto& field : structure.properties) {
    const FieldCheck check{field, bindings, record, output};
    for (const auto& relation : field.relations) {
      if (relation.ChecksPresence() != presence) continue;
      ensure_header();
      check.WriteRelation(relation);
    }

    for (const auto& group : field.conditional) {
      if (presence && !group.required) continue;
      if (!presence &&
          group.relations.empty() &&
          std::holds_alternative<std::monostate>(group.constraints)) {
        continue;
      }

      ensure_header();
      check.WriteGuard(group, presence);
    }
  }

  if (opened) output << "  return true;\n}\n";
}

void WriteNestedPath(
    const Property& field, const DeclaredType& record, std::size_t depth,
    std::string_view indent, std::ostream& output) {
  if (depth == 0 && record.enumeration) {
    return;
  }
  output << indent << "  if (context.diagnostic) {\n";

  WriteIndices(depth, indent, output);

  if (!record.enumeration) {
    output << indent << "    context.diagnostic->Prepend(\"." << field.name
           << "\");\n";
  }

  output << indent << "  }\n";
}

void WriteRecordCheck(
    const Property& field, const DeclaredType& record, const std::string& owner,
    std::string_view expression, std::size_t depth, std::string_view indent,
    std::ostream& output) {
  output << indent << "if (!::";

  for (const auto& segment : record.namespace_segments) {
    output << segment << "::";
  }

  output << "ValidatePrism(";

  if (record.enumeration && record.enumeration->is_flags) {
    output << "static_cast<" << GenerateQualifiedFlagBitsName(record) << ">("
           << expression << ")";
  } else {
    output << expression;
  }

  output << (record.enumeration ? "" : ", context") << ")) {\n";

  WriteNestedPath(field, record, depth, indent, output);

  if (record.enumeration) {
    output << indent << "  return context.Fail(\"" << owner << '.' << field.name
           << "\", ::prism::ValidationRule::"
           << (record.enumeration->is_flags ? "Flags" : "EnumMember") << ", "
           << expression << ");\n";
  } else {
    output << indent << "  return false;\n";
  }

  output << indent << "}\n";
}

void WriteTypeChecks(const FieldCheck& check) {
  const auto& type{check.reference};
  std::visit(check, type.constraints);

  const auto* declared{std::get_if<DeclaredType>(&type.definition)};
  if (!declared) return;
  if (!declared->is_external) {
    WriteRecordCheck(
        check.field, *declared, check.record, check.Expression(), check.depth,
        check.indent, check.out);
    return;
  }

  if (type.arguments.empty() || !check.Binding().sequence) return;

  // Emit the element checks first so an unconstrained sequence costs no
  // loop. Even explicit rules can disappear (e.g. @min(0) on u8).
  std::ostringstream body{};
  WriteTypeChecks({
      check.field,
      check.bindings,
      check.record,
      body,
      type.arguments.front(),
      check.depth + 1,
      check.indent + "  ",
  });
  if (body.view().empty()) return;

  check.out << check.indent << "for (::std::size_t index" << check.depth
            << "{0}; const auto& item" << check.depth << " : "
            << check.Expression() << ") {\n"
            << body.view() << check.indent << "  ++index" << check.depth
            << ";\n"
            << check.indent << "}\n";
}

void WriteValueChecks(
    const Structure& structure, const CppBindings& bindings,
    const std::string& record, std::ostream& output) {
  output << "\n[[nodiscard]] inline bool ValidatePrism(\n"
         << "    [[maybe_unused]] const " << structure.name
         << "& value, [[maybe_unused]] ::prism::ValidationContext context) {\n";

  for (const auto& field : structure.properties) {
    WriteTypeChecks({field, bindings, record, output});
  }

  WriteRelations(structure, bindings, record, RelationPass::Value, output);
  output << "  return true;\n}\n";
}

void WriteValidationOverloads(
    const Structure& structure, const std::string& record,
    std::ostream& output) {
  output << "\n[[nodiscard]] inline bool ValidatePrism(\n"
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

template <typename Predicate>
bool AnyType(const TypeReference& type, const Predicate& matches) {
  return matches(type, type.constraints) ||
         std::ranges::any_of(type.arguments, [&](const auto& argument) {
           return AnyType(argument, matches);
         });
}

template <typename Predicate>
bool AnyFieldType(const SemanticModel& model, const Predicate& matches) {
  return std::ranges::any_of(model.structures, [&](const Structure& structure) {
    return std::ranges::any_of(
        structure.properties, [&](const Property& field) {
          if (AnyType(field.type, matches)) return true;
          return std::ranges::any_of(
              field.conditional, [&](const ConditionalRules& group) {
                return matches(field.type, group.constraints);
              });
        });
  });
}
}  // namespace

void WriteValidationIncludes(
    const SemanticModel& model, const CppBindings& bindings,
    std::ostream& output) {
  if (!model.structures.empty()) {
    output << "#include \"prism/validation.h\"\n\n";
  }

  const auto needs_serialization{[&](const TypeReference& reference,
                                     const TypeConstraints& constraints) {
    const auto* rules{std::get_if<LengthConstraints>(&constraints)};
    if (!rules || !rules->max_length_bytes) return false;
    const auto& type{std::get<DeclaredType>(reference.definition)};
    return bindings.native_types.at(QualifiedName(type)).serialized_elements;
  }};
  if (AnyFieldType(model, needs_serialization)) {
    output
        << "#include \"comet/core/serialization/array_serialization.h\"\n"
        << "#include \"comet/core/serialization/container_serialization.h\"\n"
        << "#include \"comet/core/serialization/fixed_serialization.h\"\n"
        << "#include \"comet/core/serialization/math_serialization.h\"\n"
        << "#include \"comet/core/serialization/string_serialization.h\"\n\n";
  }

  const auto needs_math{
      [](const TypeReference&, const TypeConstraints& constraints) {
        return std::visit(
            [](const auto& rules) { return NeedsFinite(rules); }, constraints);
      }};
  if (AnyFieldType(model, needs_math)) {
    output
        << (bindings.comet_reflection
                ? "#include \"comet/core/math/math_scalar.h\"\n\n"
                : "#include <cmath>\n\n");
  }
}

void WriteValidators(
    const SemanticModel& model, const CppBindings& bindings,
    std::ostream& output) {
  std::string prefix{};

  for (const auto& segment : model.namespace_segments) {
    prefix += segment;
    prefix += '.';
  }

  for (const auto& structure : model.structures) {
    const auto record{Concatenate(prefix, structure.name)};

    WriteRelations(structure, bindings, record, RelationPass::Presence, output);
    WriteValueChecks(structure, bindings, record, output);
    WriteValidationOverloads(structure, record, output);
  }
}
}  // namespace cpp_detail
}  // namespace prism
