// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "prism/frontend/semantic_analyzer.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/symbol_table.h"
#include "semantic_detail.h"

namespace prism {
namespace {
using semantic_detail::AnalyzeDefault;
using semantic_detail::ReportError;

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

enum class LiteralKind {
  kBool,
  kInteger,
  kFloatingPoint,
};

LiteralKind GetLiteralKind(std::string_view spelling) {
  if (spelling == "true" || spelling == "false") {
    return LiteralKind::kBool;
  }

  if (spelling.find_first_of(".eE") != std::string_view::npos) {
    return LiteralKind::kFloatingPoint;
  }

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

bool ConvertInteger(std::uint64_t magnitude, bool negative, PrimitiveType type,
                    DefaultValue& value) {
  if (negative ? !CanRepresentNegativeInteger(type, magnitude)
               : !CanRepresentInteger(type, magnitude))
    return false;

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

  std::uint64_t magnitude{0};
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
}  // namespace

namespace semantic_detail {
bool AnalyzeDefault(std::string_view spelling, PrimitiveType type,
                    DefaultValue& value) {
  if (spelling.empty()) return true;

  switch (GetLiteralKind(spelling)) {
    case LiteralKind::kBool:
      return type == PrimitiveType::kBool && ParseBool(spelling, value);
    case LiteralKind::kInteger:
      return ParseInteger(spelling, type, value);
    case LiteralKind::kFloatingPoint:
      if (type == PrimitiveType::kF32) {
        return ParseFloating<float>(spelling, value);
      }

      if (type == PrimitiveType::kF64) {
        return ParseFloating<double>(spelling, value);
      }

      return false;
  }

  return false;
}
}  // namespace semantic_detail

namespace {
bool ResolveType(std::string_view spelling, const SymbolTable& symbols,
                 Type& type) {
  PrimitiveType primitive{};
  if (ResolvePrimitive(spelling, primitive)) {
    type = primitive;
    return true;
  }

  if (const auto* declared{symbols.FindType(spelling)}) {
    if (!declared->type_parameters.empty()) return false;
    type = *declared;
    return true;
  }

  return false;
}

bool ResolveType(const TypeExpression& expression, const SymbolTable& symbols,
                 Type& type, std::vector<Diagnostic>& diagnostics);

bool ResolveTypeArgument(const TypeExpression& argument,
                         const GenericParameter& parameter,
                         const SymbolTable& symbols, TypeArgument& value,
                         std::vector<Diagnostic>& diagnostics) {
  if (!parameter.value_type) {
    if (argument.is_value) {
      return ReportError(diagnostics, argument.span, "expected type argument");
    }

    return ResolveType(argument, symbols, value.type, diagnostics);
  }

  DefaultValue literal{};
  if (!argument.is_value ||
      GetLiteralKind(argument.name) != LiteralKind::kInteger ||
      !ParseInteger(argument.name, *parameter.value_type, literal)) {
    return ReportError(diagnostics, argument.span,
                       "invalid or out-of-range integer type argument");
  }

  value.type = *parameter.value_type;

  if (const auto* integer{std::get_if<std::int64_t>(&literal)}) {
    value.value = *integer;
  } else {
    value.value = std::get<std::uint64_t>(literal);
  }

  return true;
}

bool ResolveType(const TypeExpression& expression, const SymbolTable& symbols,
                 Type& type, std::vector<Diagnostic>& diagnostics) {
  PrimitiveType primitive{};
  if (ResolvePrimitive(expression.name, primitive)) {
    if (!expression.arguments.empty()) {
      return ReportError(diagnostics, expression.span,
                         "non-generic type cannot have type arguments");
    }

    type = primitive;
    return true;
  }

  const auto* declared{symbols.FindType(expression.name)};
  if (!declared) {
    return ReportError(diagnostics, expression.span, "unknown type");
  }

  if (expression.arguments.size() != declared->type_parameters.size()) {
    return ReportError(diagnostics, expression.span,
                       declared->type_parameters.empty()
                           ? "non-generic type cannot have type arguments"
                           : "incorrect number of type arguments");
  }

  auto resolved{*declared};
  resolved.type_arguments.reserve(expression.arguments.size());

  for (std::size_t i{0}; i < expression.arguments.size(); ++i) {
    const auto& argument{expression.arguments[i]};
    const auto& parameter{declared->type_parameters[i]};
    TypeArgument value{};

    if (!ResolveTypeArgument(argument, parameter, symbols, value,
                             diagnostics)) {
      return false;
    }

    resolved.type_arguments.push_back(std::move(value));
  }

  type = std::move(resolved);
  return true;
}

bool SameType(const Type& left, const Type& right) {
  if (left.index() != right.index()) return false;

  if (const auto* primitive{std::get_if<PrimitiveType>(&left)}) {
    return *primitive == std::get<PrimitiveType>(right);
  }

  const auto& a{std::get<DeclaredType>(left)};
  const auto& b{std::get<DeclaredType>(right)};

  if (a.name != b.name || a.namespace_segments != b.namespace_segments ||
      a.is_external != b.is_external ||
      a.type_arguments.size() != b.type_arguments.size()) {
    return false;
  }

  for (std::size_t i{0}; i < a.type_arguments.size(); ++i) {
    if (a.type_arguments[i].value != b.type_arguments[i].value ||
        !SameType(a.type_arguments[i].type, b.type_arguments[i].type)) {
      return false;
    }
  }

  return true;
}

bool AnalyzeConstructor(const PropertyDeclaration& field, const Type& type,
                        const SymbolTable& symbols, DefaultValue& value) {
  const auto* declared{symbols.FindType(field.default_value)};

  if (!declared || !declared->is_external || !SameType(type, Type{*declared})) {
    return false;
  }

  bool matched{false};

  for (const auto& signature : declared->constructors) {
    if (signature.size() != field.constructor_arguments.size()) continue;

    ConstructorDefault candidate{.type = *declared,
                                 .parameter_types = signature};

    bool valid{true};

    for (std::size_t i{0}; i < signature.size(); ++i) {
      DefaultValue argument{};

      if (!AnalyzeDefault(field.constructor_arguments[i], signature[i],
                          argument)) {
        valid = false;
        break;
      }

      std::visit(
          [&candidate](const auto& literal) {
            using T = std::remove_cvref_t<decltype(literal)>;
            if constexpr (std::is_constructible_v<ConstructorArgument, T>) {
              candidate.arguments.emplace_back(literal);
            }
          },
          argument);
    }

    if (!valid) continue;
    if (matched) return false;

    value = std::move(candidate);
    matched = true;
  }

  return matched;
}

bool AnalyzeEnums(
    const CompilationUnit& unit, SemanticModel& model, SymbolTable& symbols,
    std::vector<Diagnostic>& diagnostics) {
  for (const auto& declaration : unit.enums) {
    DeclaredType type{
        .name = std::string{declaration.name},
        .namespace_segments = model.namespace_segments};
    auto& definition{type.enumeration.emplace()};
    auto& underlying{definition.underlying};
    if (!ResolvePrimitive(declaration.underlying, underlying) ||
        !(IsSignedInteger(underlying) || IsUnsignedInteger(underlying)))
      return ReportError(
          diagnostics, declaration.span, "expected integer enum storage type");

    for (const auto& item : declaration.members) {
      DefaultValue number{};
      if (!ParseInteger(item.value, underlying, number))
        return ReportError(
            diagnostics, item.span, "invalid or out-of-range enum value");
      EnumMember member{
          .name = std::string{item.name},
          .alias = item.alias,
          .is_reserved = item.is_reserved};
      if (IsSignedInteger(underlying))
        member.value = std::get<std::int64_t>(number);
      else
        member.value = std::get<std::uint64_t>(number);
      if (!definition.CanAdd(member))
        return ReportError(
            diagnostics, item.span, "conflicting enum name, alias or value");
      definition.members.push_back(std::move(member));
    }

    if (!definition.DefaultMember())
      return ReportError(
          diagnostics, declaration.span, "enum needs a non-reserved member");
    if (IsReservedName(type.name) || !symbols.Register(type))
      return ReportError(
          diagnostics, declaration.span, "duplicate or reserved enum name");
    model.enums.push_back(std::move(type));
  }
  return true;
}

bool AnalyzeProperty(const PropertyDeclaration& field, Structure& structure,
                     const SymbolTable& symbols,
                     std::vector<Diagnostic>& diagnostics) {
  Type type{};
  if (!ResolveType(field.type, symbols, type, diagnostics)) return false;

  if (IsReservedName(field.name)) {
    return ReportError(diagnostics, field.span, "reserved primitive type name");
  }

  const auto& alias{field.authoring.alias};
  if (alias == field.name)
    return ReportError(diagnostics, field.span, "redundant property alias");

  // Reserve both spellings so a renamed property cannot hide another field.
  for (const auto& previous : structure.properties) {
    if (previous.name == field.name)
      return ReportError(diagnostics, field.span, "duplicate property");
    if (previous.authoring.alias == field.name ||
        (!alias.empty() &&
         (alias == previous.name || alias == previous.authoring.alias)))
      return ReportError(diagnostics, field.span, "conflicting property alias");
  }

  DefaultValue value{};
  const auto* declared{std::get_if<DeclaredType>(&type)};
  if (declared && declared->enumeration) {
    const auto& definition{*declared->enumeration};
    const auto* member{definition.DefaultMember()};
    if (!field.default_value.empty()) {
      member = definition.FindMember(field.default_value);
      if (!member || field.default_qualifier != declared->name)
        return ReportError(
            diagnostics, field.default_span,
            "expected a qualified member of the declared enum");
    }
    std::visit([&](auto number) { value = number; }, member->value);
  } else if (!field.default_qualifier.empty()) {
    return ReportError(
        diagnostics, field.default_span,
        "enum default requires an enum property");
  } else if (field.default_is_constructor) {
    if (!AnalyzeConstructor(field, type, symbols, value)) {
      return ReportError(diagnostics, field.default_span,
                         "invalid or ambiguous constructor");
    }
  } else if (field.default_is_identifier) {
    const auto* constant{symbols.FindConstant(field.default_value)};
    if (!constant || !SameType(type, constant->type)) {
      return ReportError(diagnostics, field.default_span,
                         "unknown constant or incompatible constant type");
    }
    value = *constant;
  } else if (const auto* primitive = std::get_if<PrimitiveType>(&type)) {
    if (!AnalyzeDefault(field.default_value, *primitive, value)) {
      return ReportError(diagnostics, field.default_span,
                         "invalid or out-of-range default value");
    }
  } else if (!field.default_value.empty()) {
    return ReportError(diagnostics, field.default_span,
                       "custom type defaults are not supported");
  }

  Property property{
      .name = std::string{field.name},
      .type = std::move(type),
      .default_value = std::move(value),
      .authoring = field.authoring,
      .metadata = field.metadata};
  if (!semantic_detail::AnalyzeConstraints(field, property, diagnostics)) {
    return false;
  }
  structure.properties.push_back(std::move(property));

  return true;
}

bool DeclareStructures(const CompilationUnit& unit, SemanticModel& model,
                       SymbolTable& symbols,
                       std::vector<Diagnostic>& diagnostics) {
  model.structures.reserve(unit.structures.size());

  for (const auto& declaration : unit.structures) {
    if (IsReservedName(declaration.name)) {
      return ReportError(diagnostics, declaration.span,
                         "reserved primitive type name");
    }

    if (!symbols.Register(
            DeclaredType{.name = std::string{declaration.name},
                         .namespace_segments = model.namespace_segments})) {
      return ReportError(diagnostics, declaration.span, "duplicate structure");
    }

    model.structures.push_back(
        {.metadata = declaration.metadata,
         .name = std::string{declaration.name},
         .declaration_index = model.structures.size()});
  }

  return true;
}

enum class VisitState { kUnvisited, kVisiting, kVisited };

bool VisitStructure(std::size_t index, const CompilationUnit& unit,
                    const SemanticModel& model, std::vector<VisitState>& states,
                    std::vector<std::size_t>& order,
                    std::vector<Diagnostic>& diagnostics);

bool VisitType(const Type& type, const CompilationUnit& unit,
               const SemanticModel& model, std::vector<VisitState>& states,
               std::vector<std::size_t>& order,
               std::vector<Diagnostic>& diagnostics) {
  const auto* declared{std::get_if<DeclaredType>(&type)};
  if (!declared) return true;

  // Conservatively require complete types for native generic arguments.
  for (const auto& argument : declared->type_arguments) {
    if (!VisitType(argument.type, unit, model, states, order, diagnostics)) {
      return false;
    }
  }

  if (declared->enumeration ||
      declared->is_external ||
      !declared->header_path.empty())
    return true;

  for (std::size_t i{0}; i < model.structures.size(); ++i) {
    if (model.structures[i].name == declared->name) {
      return VisitStructure(i, unit, model, states, order, diagnostics);
    }
  }

  return true;
}

bool VisitStructure(std::size_t index, const CompilationUnit& unit,
                    const SemanticModel& model, std::vector<VisitState>& states,
                    std::vector<std::size_t>& order,
                    std::vector<Diagnostic>& diagnostics) {
  if (states[index] == VisitState::kVisited) return true;

  if (states[index] == VisitState::kVisiting) {
    return ReportError(diagnostics, unit.structures[index].span,
                       "circular structure dependency");
  }

  states[index] = VisitState::kVisiting;
  for (const auto& property : model.structures[index].properties) {
    if (!VisitType(property.type, unit, model, states, order, diagnostics)) {
      return false;
    }
  }

  states[index] = VisitState::kVisited;
  order.push_back(index);
  return true;
}

bool OrderStructures(const CompilationUnit& unit, SemanticModel& model,
                     std::vector<Diagnostic>& diagnostics) {
  std::vector states(model.structures.size(), VisitState::kUnvisited);
  std::vector<std::size_t> order{};

  for (std::size_t i{0}; i < model.structures.size(); ++i) {
    if (!VisitStructure(i, unit, model, states, order, diagnostics))
      return false;
  }

  std::vector<Structure> sorted{};
  sorted.reserve(order.size());

  for (const auto index : order) {
    sorted.push_back(std::move(model.structures[index]));
  }

  model.structures = std::move(sorted);
  return true;
}

void AnalyzeNamespace(const CompilationUnit& unit, SemanticModel& model) {
  model.namespace_segments.reserve(unit.namespace_segments.size());

  for (const auto& segment : unit.namespace_segments) {
    model.namespace_segments.emplace_back(segment);
  }
}

bool AnalyzeConstructorSignatures(const ExternalTypeDeclaration& declaration,
                                  DeclaredType& type,
                                  std::vector<Diagnostic>& diagnostics) {
  type.constructors.reserve(declaration.constructors.size());

  for (const auto& parameters : declaration.constructors) {
    std::vector<PrimitiveType> signature{};
    signature.reserve(parameters.size());

    for (const auto parameter : parameters) {
      PrimitiveType primitive{};
      if (!ResolvePrimitive(parameter, primitive)) {
        return ReportError(diagnostics, declaration.span,
                           "constructor parameters must be primitive types");
      }

      signature.push_back(primitive);
    }

    for (const auto& previous : type.constructors) {
      if (previous == signature) {
        return ReportError(diagnostics, declaration.span,
                           "duplicate constructor signature");
      }
    }

    type.constructors.push_back(std::move(signature));
  }

  return true;
}

bool AnalyzeGenericParameters(const ExternalTypeDeclaration& declaration,
                              DeclaredType& type,
                              std::vector<Diagnostic>& diagnostics) {
  type.type_parameters.reserve(declaration.type_parameters.size());
  for (const auto& parameter : declaration.type_parameters) {
    if (IsReservedName(parameter.name)) {
      return ReportError(diagnostics, parameter.span,
                         "reserved type parameter name");
    }

    if (ContainsName(type.type_parameters, parameter.name)) {
      return ReportError(diagnostics, parameter.span,
                         "duplicate type parameter");
    }

    GenericParameter resolved{.name = std::string{parameter.name}};

    if (!parameter.value_type.empty()) {
      PrimitiveType primitive{};
      if (!ResolvePrimitive(parameter.value_type, primitive) ||
          (!IsSignedInteger(primitive) && !IsUnsignedInteger(primitive))) {
        return ReportError(diagnostics, parameter.span,
                           "value parameter must have integer type");
      }

      resolved.value_type = primitive;
    }

    type.type_parameters.push_back(std::move(resolved));
  }

  return true;
}

bool AnalyzeExternalTypes(const CompilationUnit& unit, SemanticModel& model,
                          SymbolTable& symbols,
                          std::vector<Diagnostic>& diagnostics) {
  model.external_types.reserve(unit.external_types.size());

  for (const auto& declaration : unit.external_types) {
    DeclaredType type{
        .name = std::string{declaration.name},
        .namespace_segments = model.namespace_segments,
        .is_external = true,
        .is_sized = declaration.is_sized,
    };

    if (!AnalyzeGenericParameters(declaration, type, diagnostics)) return false;

    if (!declaration.components.empty()) {
      auto& components{type.components.emplace()};
      if (!type.type_parameters.empty() ||
          !ResolvePrimitive(declaration.components.front(), components.type) ||
          !IsNumericType(components.type))
        return ReportError(
            diagnostics, declaration.span,
            "@components requires a numeric scalar and a non-generic type");
      for (std::size_t i{1}; i < declaration.components.size(); ++i) {
        const auto name{declaration.components[i]};
        if (std::find(components.names.begin(), components.names.end(), name) !=
            components.names.end())
          return ReportError(
              diagnostics, declaration.span, "duplicate component name");
        components.names.emplace_back(name);
      }
    }

    if (!type.type_parameters.empty() && !declaration.constructors.empty()) {
      return ReportError(diagnostics, declaration.span,
                         "generic constructors are not yet supported");
    }

    if (!AnalyzeConstructorSignatures(declaration, type, diagnostics)) {
      return false;
    }

    if (!symbols.Register(type)) {
      return ReportError(diagnostics, declaration.span,
                         "duplicate or reserved external type");
    }

    model.external_types.push_back(std::move(type));
  }

  return true;
}

bool AnalyzeExternalConstants(const CompilationUnit& unit, SemanticModel& model,
                              SymbolTable& symbols,
                              std::vector<Diagnostic>& diagnostics) {
  model.external_constants.reserve(unit.external_constants.size());

  for (const auto& declaration : unit.external_constants) {
    Type type{};
    if (!ResolveType(declaration.type, symbols, type)) {
      return ReportError(diagnostics, declaration.span,
                         "unknown constant type");
    }

    if (const auto* declared{std::get_if<DeclaredType>(&type)};
        declared && !declared->is_external) {
      return ReportError(
          diagnostics, declaration.span,
          "external constant requires a primitive or external type");
    }

    DeclaredConstant constant{.name = std::string{declaration.name},
                              .namespace_segments = model.namespace_segments,
                              .type = std::move(type)};
    if (!symbols.Register(constant)) {
      return ReportError(diagnostics, declaration.span, "duplicate constant");
    }

    model.external_constants.push_back(std::move(constant));
  }

  return true;
}

bool AnalyzeStructure(const StructureDeclaration& declaration,
                      Structure& structure, const SymbolTable& symbols,
                      std::vector<Diagnostic>& diagnostics) {
  structure.properties.reserve(declaration.properties.size());

  for (const auto& field : declaration.properties) {
    if (!AnalyzeProperty(field, structure, symbols, diagnostics)) return false;
  }

  return semantic_detail::AnalyzeRelationships(
      declaration, structure, diagnostics);
}

bool AnalyzeStructures(const CompilationUnit& unit, SemanticModel& model,
                       SymbolTable& symbols,
                       std::vector<Diagnostic>& diagnostics) {
  if (!DeclareStructures(unit, model, symbols, diagnostics)) return false;

  for (std::size_t i{0}; i < unit.structures.size(); ++i) {
    if (!AnalyzeStructure(unit.structures[i], model.structures[i], symbols,
                          diagnostics)) {
      return false;
    }
  }

  return OrderStructures(unit, model, diagnostics);
}
}  // namespace

bool Analyze(const CompilationUnit& unit, SemanticModel& model,
             std::vector<Diagnostic>& diagnostics,
             const std::vector<Symbol>& imports) {
  SemanticModel analyzed{};
  AnalyzeNamespace(unit, analyzed);

  SymbolTable symbols{};

  for (const auto& imported : imports) {
    if (const auto* type{std::get_if<DeclaredType>(&imported)}) {
      analyzed.imports.push_back(*type);
    } else {
      analyzed.imported_constants.push_back(
          std::get<DeclaredConstant>(imported));
    }

    if (!symbols.Register(imported)) {
      model = {};
      return ReportError(diagnostics, {}, "duplicate or reserved import");
    }
  }

  if (!AnalyzeExternalTypes(unit, analyzed, symbols, diagnostics) ||
      !AnalyzeExternalConstants(unit, analyzed, symbols, diagnostics) ||
      !AnalyzeEnums(unit, analyzed, symbols, diagnostics) ||
      !AnalyzeStructures(unit, analyzed, symbols, diagnostics)) {
    model = {};
    return false;
  }

  model = std::move(analyzed);
  return true;
}
}  // namespace prism
