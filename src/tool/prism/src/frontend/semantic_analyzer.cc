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
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "literal.h"
#include "prism/semantic/symbol_table.h"
#include "property_constraints.h"
#include "property_relationships.h"
#include "semantic_diagnostic.h"

namespace prism {
namespace {
using semantic_detail::AnalyzeDefault;
using semantic_detail::ParseInteger;
using semantic_detail::ReportError;

bool IsReservedName(std::string_view name) {
  PrimitiveType type{};
  return ResolvePrimitive(name, type);
}

bool ResolveIntegerType(std::string_view name, PrimitiveType& type) {
  return ResolvePrimitive(name, type) &&
         (IsSignedInteger(type) || IsUnsignedInteger(type));
}

bool ResolveType(
    std::string_view spelling, const SymbolTable& symbols, Type& type) {
  PrimitiveType primitive{};
  if (ResolvePrimitive(spelling, primitive)) {
    type = primitive;
    return true;
  }

  if (const auto* declared{symbols.FindType(spelling)}) {
    if (!declared->type_parameters.empty()) {
      return false;
    }

    type = *declared;
    return true;
  }

  return false;
}

bool ResolveType(
    const TypeExpression& expression, const SymbolTable& symbols,
    TypeReference& reference, std::vector<Diagnostic>& diagnostics);

bool ResolveTypeArgument(
    const TypeExpression& argument, const GenericParameter& parameter,
    const SymbolTable& symbols, TypeReference& value,
    std::vector<Diagnostic>& diagnostics) {
  if (!parameter.value_type) {
    if (argument.is_value) {
      return ReportError(diagnostics, argument.span, "expected type argument");
    }

    return ResolveType(argument, symbols, value, diagnostics);
  }

  DefaultValue literal{};
  if (!argument.is_value ||
      !ParseInteger(argument.name, *parameter.value_type, literal)) {
    return ReportError(
        diagnostics, argument.span,
        "invalid or out-of-range integer type argument");
  }

  value.definition = *parameter.value_type;

  if (const auto* integer{std::get_if<std::int64_t>(&literal)}) {
    value.value = *integer;
  } else {
    value.value = std::get<std::uint64_t>(literal);
  }

  return true;
}

bool ResolveType(
    const TypeExpression& expression, const SymbolTable& symbols,
    TypeReference& reference, std::vector<Diagnostic>& diagnostics) {
  PrimitiveType primitive{};
  if (ResolvePrimitive(expression.name, primitive)) {
    if (!expression.arguments.empty()) {
      return ReportError(
          diagnostics, expression.span,
          "non-generic type cannot have type arguments");
    }

    reference.definition = primitive;
    return semantic_detail::AnalyzeTypeConstraints(
        expression, reference, diagnostics);
  }

  const auto* declared{symbols.FindType(expression.name)};
  if (!declared) {
    return ReportError(diagnostics, expression.span, "unknown type");
  }

  if (expression.arguments.size() != declared->type_parameters.size()) {
    return ReportError(
        diagnostics, expression.span,
        declared->type_parameters.empty()
            ? "non-generic type cannot have type arguments"
            : "incorrect number of type arguments");
  }

  reference.definition = *declared;
  reference.arguments.reserve(expression.arguments.size());

  for (std::size_t i{0}; i < expression.arguments.size(); ++i) {
    const auto& argument{expression.arguments[i]};
    const auto& parameter{declared->type_parameters[i]};
    TypeReference value{};

    if (!ResolveTypeArgument(
            argument, parameter, symbols, value, diagnostics)) {
      return false;
    }

    reference.arguments.push_back(std::move(value));
  }

  return semantic_detail::AnalyzeTypeConstraints(
      expression, reference, diagnostics);
}

// A named constant or constructor can only supply a non-generic default.
// Bounds belong to the use site and do not change the declared type.
bool MatchesDefaultType(const TypeReference& reference, const Type& type) {
  if (!reference.arguments.empty()) return false;
  const auto& definition{reference.definition};
  if (definition.index() != type.index()) return false;

  if (const auto* primitive{std::get_if<PrimitiveType>(&definition)}) {
    return *primitive == std::get<PrimitiveType>(type);
  }

  const auto& a{std::get<DeclaredType>(definition)};
  const auto& b{std::get<DeclaredType>(type)};
  return a.name == b.name &&
         a.namespace_segments == b.namespace_segments &&
         a.is_external == b.is_external;
}

bool ParseConstructorArguments(
    const PropertyDeclaration& field, ConstructorDefault& candidate) {
  const auto& signature{candidate.parameter_types};
  candidate.arguments.reserve(signature.size());

  for (std::size_t i{0}; i < signature.size(); ++i) {
    DefaultValue argument{};
    if (!AnalyzeDefault(
            field.constructor_arguments[i], signature[i], argument)) {
      return false;
    }

    const auto literal{semantic_detail::GetLiteral(argument)};
    if (!literal) return false;
    candidate.arguments.push_back(*literal);
  }

  return true;
}

bool AnalyzeConstructor(
    const PropertyDeclaration& field, const TypeReference& type,
    const SymbolTable& symbols, DefaultValue& value) {
  const auto* declared{symbols.FindType(field.default_value)};
  if (!declared ||
      !declared->is_external ||
      !MatchesDefaultType(type, Type{*declared})) {
    return false;
  }

  bool matched{false};
  for (const auto& signature : declared->constructors) {
    if (signature.size() != field.constructor_arguments.size()) {
      continue;
    }

    ConstructorDefault candidate{
        .type = *declared, .parameter_types = signature};
    if (!ParseConstructorArguments(field, candidate)) {
      continue;
    }

    // A second matching overload makes the constructor ambiguous.
    if (matched) return false;
    value = std::move(candidate);
    matched = true;
  }

  return matched;
}

bool ResolveFlagCombination(
    const EnumMemberDeclaration& item, const Enumeration& definition,
    DefaultValue& number) {
  std::uint64_t mask{0};

  for (const auto name : item.flags) {
    const auto* member{definition.FindMember(name)};
    if (!member) return false;

    const auto bits{std::get<std::uint64_t>(member->value)};
    if (bits == 0 || (mask & bits) != 0) return false;

    mask |= bits;
  }

  number = mask;
  return true;
}

bool AnalyzeEnumMember(
    const EnumMemberDeclaration& item, Enumeration& definition,
    std::vector<Diagnostic>& diagnostics) {
  DefaultValue number{};
  if (!item.flags.empty()) {
    if (!ResolveFlagCombination(item, definition, number)) {
      return ReportError(
          diagnostics, item.span,
          "expected distinct, previously declared flag bits");
    }
  } else if (!ParseInteger(item.value, definition.underlying, number)) {
    return ReportError(
        diagnostics, item.span, "invalid or out-of-range enum value");
  }

  EnumMember member{
      .name = std::string{item.name},
      .alias = item.alias,
      .is_reserved = item.is_reserved,
  };

  if (IsSignedInteger(definition.underlying)) {
    member.value = std::get<std::int64_t>(number);
  } else {
    member.value = std::get<std::uint64_t>(number);
  }

  if (!definition.CanAdd(member)) {
    return ReportError(
        diagnostics, item.span,
        "invalid or conflicting enum name, alias or value");
  }

  definition.members.push_back(std::move(member));
  return true;
}

bool AnalyzeEnum(
    const EnumDeclaration& declaration, SemanticModel& model,
    SymbolTable& symbols, std::vector<Diagnostic>& diagnostics) {
  DeclaredType type{
      .name = std::string{declaration.name},
      .namespace_segments = model.namespace_segments,
  };

  auto& definition{type.enumeration.emplace()};
  definition.is_flags = declaration.is_flags;
  if (!ResolveIntegerType(declaration.underlying, definition.underlying)) {
    return ReportError(
        diagnostics, declaration.span, "expected integer enum storage type");
  }

  if (definition.is_flags && !IsUnsignedInteger(definition.underlying)) {
    return ReportError(
        diagnostics, declaration.span,
        "flags require an unsigned storage type");
  }

  definition.members.reserve(declaration.members.size());
  for (const auto& item : declaration.members) {
    if (!AnalyzeEnumMember(item, definition, diagnostics)) {
      return false;
    }
  }

  if (!definition.HasValidCombinations()) {
    return ReportError(
        diagnostics, declaration.span,
        "flag combination uses reserved or undeclared bits");
  }

  if (!definition.DefaultMember()) {
    return ReportError(
        diagnostics, declaration.span, "enum needs a non-reserved member");
  }

  if (IsReservedName(type.name) || !symbols.Register(type)) {
    return ReportError(
        diagnostics, declaration.span, "duplicate or reserved enum name");
  }

  model.enums.push_back(std::move(type));
  return true;
}

bool AnalyzeEnums(
    const CompilationUnit& unit, SemanticModel& model, SymbolTable& symbols,
    std::vector<Diagnostic>& diagnostics) {
  model.enums.reserve(unit.enums.size());
  for (const auto& declaration : unit.enums) {
    if (!AnalyzeEnum(declaration, model, symbols, diagnostics)) {
      return false;
    }
  }

  return true;
}

bool ValidatePropertyName(
    const PropertyDeclaration& field, const Structure& structure,
    std::vector<Diagnostic>& diagnostics) {
  if (IsReservedName(field.name)) {
    return ReportError(diagnostics, field.span, "reserved primitive type name");
  }

  const auto& alias{field.authoring.alias};
  if (alias == field.name) {
    return ReportError(diagnostics, field.span, "redundant property alias");
  }

  for (const auto& previous : structure.properties) {
    if (previous.name == field.name) {
      return ReportError(diagnostics, field.span, "duplicate property");
    }

    if (previous.authoring.alias == field.name ||
        (!alias.empty() &&
         (alias == previous.name || alias == previous.authoring.alias))) {
      return ReportError(diagnostics, field.span, "conflicting property alias");
    }
  }

  return true;
}

bool AnalyzeEnumDefault(
    const PropertyDeclaration& field, const DeclaredType& type,
    DefaultValue& value, std::vector<Diagnostic>& diagnostics) {
  const auto& definition{*type.enumeration};

  // A required mask without an explicit default starts empty.
  if (definition.is_flags &&
      field.authoring.is_required &&
      field.default_value.empty()) {
    return true;
  }

  const auto* member{definition.DefaultMember()};

  if (!field.default_value.empty()) {
    member = definition.FindMember(field.default_value);
    if (!member || field.default_qualifier != type.name) {
      return ReportError(
          diagnostics, field.default_span,
          "expected a qualified member of the declared enum");
    }
  } else if (!member) {
    return ReportError(
        diagnostics, field.span, "enum needs a non-reserved member");
  }

  std::visit([&value](auto number) { value = number; }, member->value);
  return true;
}

bool AnalyzeConstantDefault(
    const PropertyDeclaration& field, const SymbolTable& symbols,
    Property& property, std::vector<Diagnostic>& diagnostics) {
  const auto* constant{symbols.FindConstant(field.default_value)};
  const auto* type{std::get_if<PrimitiveType>(&property.type.definition)};

  if (!constant &&
      type &&
      AnalyzeDefault(field.default_value, *type, property.default_value)) {
    return true;
  }

  if (!constant || !MatchesDefaultType(property.type, constant->type)) {
    return ReportError(
        diagnostics, field.default_span,
        "unknown constant or incompatible constant type");
  }

  property.default_value = *constant;
  return true;
}

bool AnalyzePropertyDefault(
    const PropertyDeclaration& field, const SymbolTable& symbols,
    Property& property, std::vector<Diagnostic>& diagnostics) {
  auto& value{property.default_value};
  const auto* declared{std::get_if<DeclaredType>(&property.type.definition)};

  // Enums also need a member when the author omits the default.
  if (declared && declared->enumeration) {
    return AnalyzeEnumDefault(field, *declared, value, diagnostics);
  }

  if (field.default_value.empty()) return true;

  if (!field.default_qualifier.empty()) {
    return ReportError(
        diagnostics, field.default_span,
        "enum default requires an enum property");
  }

  if (field.default_is_constructor) {
    if (!AnalyzeConstructor(field, property.type, symbols, value)) {
      return ReportError(
          diagnostics, field.default_span, "invalid or ambiguous constructor");
    }

    return true;
  }

  if (field.default_is_identifier) {
    return AnalyzeConstantDefault(field, symbols, property, diagnostics);
  }

  const auto* primitive{std::get_if<PrimitiveType>(&property.type.definition)};
  if (!primitive) {
    return ReportError(
        diagnostics, field.default_span,
        "custom type defaults are not supported");
  }

  if (!AnalyzeDefault(field.default_value, *primitive, value)) {
    return ReportError(
        diagnostics, field.default_span,
        "invalid or out-of-range default value");
  }

  return true;
}

// Only literal defaults are known here. Bindings supply native constants.
template <typename T>
bool AcceptsDefault(
    const NumericConstraints<T>& bounds, const DefaultValue& value) {
  const auto* number{std::get_if<T>(&value)};
  return !number ||
         (bounds.AcceptsMinimum(*number) && bounds.AcceptsMaximum(*number));
}

bool ValidateDefault(const Property& property) {
  return std::visit(
      [&](const auto& rules) {
        if constexpr (requires {
                        AcceptsDefault(rules, property.default_value);
                      }) {
          return AcceptsDefault(rules, property.default_value);
        }
        return true;
      },
      property.type.constraints);
}

bool AnalyzeProperty(
    const PropertyDeclaration& field, Structure& structure,
    const SymbolTable& symbols, std::vector<Diagnostic>& diagnostics) {
  Property property{};
  if (!ResolveType(field.type, symbols, property.type, diagnostics)) {
    return false;
  }

  if (!ValidatePropertyName(field, structure, diagnostics)) {
    return false;
  }
  if (!AnalyzePropertyDefault(field, symbols, property, diagnostics)) {
    return false;
  }

  property.name = field.name;
  property.authoring = field.authoring;
  property.metadata = field.metadata;

  if (!ValidateDefault(property)) {
    return ReportError(
        diagnostics, field.default_span,
        "default value violates validation bounds");
  }

  structure.properties.push_back(std::move(property));
  return true;
}

bool DeclareStructures(
    const CompilationUnit& unit, SemanticModel& model, SymbolTable& symbols,
    std::vector<Diagnostic>& diagnostics) {
  model.structures.reserve(unit.structures.size());

  for (const auto& declaration : unit.structures) {
    if (IsReservedName(declaration.name)) {
      return ReportError(
          diagnostics, declaration.span, "reserved primitive type name");
    }

    if (!symbols.Register(
            DeclaredType{
                .name = std::string{declaration.name},
                .namespace_segments = model.namespace_segments})) {
      return ReportError(diagnostics, declaration.span, "duplicate structure");
    }

    model.structures.push_back({
        .metadata = declaration.metadata,
        .name = std::string{declaration.name},
        .declaration_index = model.structures.size(),
    });
  }

  return true;
}

enum class VisitState { kUnvisited, kVisiting, kVisited };

bool VisitStructure(
    std::size_t index, const CompilationUnit& unit, const SemanticModel& model,
    std::vector<VisitState>& states, std::vector<std::size_t>& order,
    std::vector<Diagnostic>& diagnostics);

// Only structures defined in this unit participate in declaration ordering.
// Enums are already defined. Native and imported types come from other headers.
bool NeedsLocalOrdering(const DeclaredType& type) {
  return !type.enumeration && !type.is_external && type.header_path.empty();
}

bool VisitType(
    const TypeReference& reference, const CompilationUnit& unit,
    const SemanticModel& model, std::vector<VisitState>& states,
    std::vector<std::size_t>& order, std::vector<Diagnostic>& diagnostics) {
  const auto* declared{std::get_if<DeclaredType>(&reference.definition)};
  if (!declared) return true;

  // Conservatively require complete types for native generic arguments.
  for (const auto& argument : reference.arguments) {
    if (!VisitType(argument, unit, model, states, order, diagnostics)) {
      return false;
    }
  }

  if (!NeedsLocalOrdering(*declared)) return true;

  const auto dependency{
      std::ranges::find(model.structures, declared->name, &Structure::name)};
  if (dependency != model.structures.end()) {
    return VisitStructure(
        dependency->declaration_index, unit, model, states, order, diagnostics);
  }

  return true;
}

bool VisitStructure(
    std::size_t index, const CompilationUnit& unit, const SemanticModel& model,
    std::vector<VisitState>& states, std::vector<std::size_t>& order,
    std::vector<Diagnostic>& diagnostics) {
  if (states[index] == VisitState::kVisited) return true;

  if (states[index] == VisitState::kVisiting) {
    return ReportError(
        diagnostics, unit.structures[index].span,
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

bool OrderStructures(
    const CompilationUnit& unit, SemanticModel& model,
    std::vector<Diagnostic>& diagnostics) {
  std::vector states(model.structures.size(), VisitState::kUnvisited);
  std::vector<std::size_t> order{};

  order.reserve(model.structures.size());
  for (std::size_t i{0}; i < model.structures.size(); ++i) {
    if (!VisitStructure(i, unit, model, states, order, diagnostics)) {
      return false;
    }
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

bool AnalyzeConstructorSignatures(
    const ExternalTypeDeclaration& declaration, DeclaredType& type,
    std::vector<Diagnostic>& diagnostics) {
  type.constructors.reserve(declaration.constructors.size());

  for (const auto& parameters : declaration.constructors) {
    std::vector<PrimitiveType> signature{};
    signature.reserve(parameters.size());

    for (const auto parameter : parameters) {
      PrimitiveType primitive{};
      if (!ResolvePrimitive(parameter, primitive)) {
        return ReportError(
            diagnostics, declaration.span,
            "constructor parameters must be primitive types");
      }

      signature.push_back(primitive);
    }

    if (std::ranges::find(type.constructors, signature) !=
        type.constructors.end()) {
      return ReportError(
          diagnostics, declaration.span, "duplicate constructor signature");
    }

    type.constructors.push_back(std::move(signature));
  }

  return true;
}

bool AnalyzeGenericParameters(
    const ExternalTypeDeclaration& declaration, DeclaredType& type,
    std::vector<Diagnostic>& diagnostics) {
  type.type_parameters.reserve(declaration.type_parameters.size());

  for (const auto& parameter : declaration.type_parameters) {
    if (IsReservedName(parameter.name)) {
      return ReportError(
          diagnostics, parameter.span, "reserved type parameter name");
    }

    const auto previous{std::ranges::find(
        type.type_parameters, parameter.name, &GenericParameter::name)};
    if (previous != type.type_parameters.end()) {
      return ReportError(
          diagnostics, parameter.span, "duplicate type parameter");
    }

    GenericParameter resolved{.name = std::string{parameter.name}};

    if (!parameter.value_type.empty()) {
      PrimitiveType primitive{};
      if (!ResolveIntegerType(parameter.value_type, primitive)) {
        return ReportError(
            diagnostics, parameter.span,
            "value parameter must have integer type");
      }

      resolved.value_type = primitive;
    }

    type.type_parameters.push_back(std::move(resolved));
  }

  return true;
}

bool AnalyzeComponents(
    const ExternalTypeDeclaration& declaration, DeclaredType& type,
    std::vector<Diagnostic>& diagnostics) {
  if (declaration.components.empty()) return true;

  auto& components{type.components.emplace()};
  if (!type.type_parameters.empty() ||
      !ResolvePrimitive(declaration.components.front(), components.type) ||
      !IsNumericType(components.type)) {
    return ReportError(
        diagnostics, declaration.span,
        "@components requires a numeric scalar and a non-generic type");
  }

  // The scalar type precedes the component names in @components(f32, x, y).
  auto& names{components.names};
  names.reserve(declaration.components.size() - 1);

  for (std::size_t i{1}; i < declaration.components.size(); ++i) {
    const auto name{declaration.components[i]};
    if (std::ranges::find(names, name) != names.end()) {
      return ReportError(
          diagnostics, declaration.span, "duplicate component name");
    }

    names.emplace_back(name);
  }

  return true;
}

bool AnalyzeExternalTypes(
    const CompilationUnit& unit, SemanticModel& model, SymbolTable& symbols,
    std::vector<Diagnostic>& diagnostics) {
  model.external_types.reserve(unit.external_types.size());

  for (const auto& declaration : unit.external_types) {
    DeclaredType type{
        .name = std::string{declaration.name},
        .namespace_segments = model.namespace_segments,
        .is_external = true,
        .is_sized = declaration.is_sized,
    };

    if (!AnalyzeGenericParameters(declaration, type, diagnostics)) {
      return false;
    }

    if (!AnalyzeComponents(declaration, type, diagnostics)) {
      return false;
    }

    if (!type.type_parameters.empty() && !declaration.constructors.empty()) {
      return ReportError(
          diagnostics, declaration.span,
          "generic constructors are not yet supported");
    }

    if (!AnalyzeConstructorSignatures(declaration, type, diagnostics)) {
      return false;
    }

    if (!symbols.Register(type)) {
      return ReportError(
          diagnostics, declaration.span, "duplicate or reserved external type");
    }

    model.external_types.push_back(std::move(type));
  }

  return true;
}

bool AnalyzeExternalConstants(
    const CompilationUnit& unit, SemanticModel& model, SymbolTable& symbols,
    std::vector<Diagnostic>& diagnostics) {
  model.external_constants.reserve(unit.external_constants.size());

  for (const auto& declaration : unit.external_constants) {
    Type type{};
    if (!ResolveType(declaration.type, symbols, type)) {
      return ReportError(
          diagnostics, declaration.span, "unknown constant type");
    }

    if (const auto* declared{std::get_if<DeclaredType>(&type)};
        declared && !declared->is_external) {
      return ReportError(
          diagnostics, declaration.span,
          "external constant requires a primitive or external type");
    }

    DeclaredConstant constant{
        .name = std::string{declaration.name},
        .namespace_segments = model.namespace_segments,
        .type = std::move(type),
    };

    if (!symbols.Register(constant)) {
      return ReportError(diagnostics, declaration.span, "duplicate constant");
    }

    model.external_constants.push_back(std::move(constant));
  }

  return true;
}

bool AnalyzeStructure(
    const StructureDeclaration& declaration, Structure& structure,
    const SymbolTable& symbols, std::vector<Diagnostic>& diagnostics) {
  structure.properties.reserve(declaration.properties.size());

  for (const auto& field : declaration.properties) {
    if (!AnalyzeProperty(field, structure, symbols, diagnostics)) {
      return false;
    }
  }

  return semantic_detail::AnalyzeRelationships(
      declaration, structure, diagnostics);
}

bool AnalyzeStructures(
    const CompilationUnit& unit, SemanticModel& model, SymbolTable& symbols,
    std::vector<Diagnostic>& diagnostics) {
  if (!DeclareStructures(unit, model, symbols, diagnostics)) {
    return false;
  }

  for (std::size_t i{0}; i < unit.structures.size(); ++i) {
    if (!AnalyzeStructure(
            unit.structures[i], model.structures[i], symbols, diagnostics)) {
      return false;
    }
  }

  return OrderStructures(unit, model, diagnostics);
}
}  // namespace

bool Analyze(
    const CompilationUnit& unit, SemanticModel& model,
    std::vector<Diagnostic>& diagnostics, const std::vector<Symbol>& imports) {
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
