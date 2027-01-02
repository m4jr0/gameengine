// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "prism/generator/schema_generator.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <nlohmann/json.hpp>
#include <ostream>
#include <type_traits>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "prism/schema/format.h"

namespace prism {
namespace {
using Json = nlohmann::ordered_json;
namespace keys = schema::keys;

std::string QualifiedName(
    const std::vector<std::string>& segments, std::string_view name = {}) {
  std::string result{};

  for (const auto& segment : segments) {
    if (!result.empty()) result += '.';
    result += segment;
  }

  if (!name.empty()) {
    if (!result.empty()) result += '.';
    result += name;
  }

  return result;
}

template <typename Range, typename Encode>
Json EncodeArray(const Range& values, Encode encode) {
  auto result = Json::array();
  for (const auto& value : values) result.push_back(encode(value));
  return result;
}

Json EncodeLiteral(const auto& literal) {
  return std::visit([](auto value) -> Json { return value; }, literal);
}

std::string EncodeTypeName(const Type& type) {
  if (const auto* primitive{std::get_if<PrimitiveType>(&type)}) {
    return std::string{PrimitiveName(*primitive)};
  }

  const auto& declared{std::get<DeclaredType>(type)};
  return QualifiedName(declared.namespace_segments, declared.name);
}

void EncodeTypeConstraints(const TypeConstraints& constraints, Json& result);

Json EncodeType(const TypeReference& reference) {
  const auto name{EncodeTypeName(reference.definition)};
  if (reference.arguments.empty()) return name;

  auto arguments = EncodeArray(
      reference.arguments, [](const TypeReference& argument) -> Json {
        auto type = EncodeType(argument);
        if (argument.value) {
          return {
              {keys::kType, std::move(type)},
              {keys::kValue, EncodeLiteral(*argument.value)}};
        }

        // Keep ordinary arguments compact. A constrained argument carries
        // its own rules alongside its type, just like a property.
        if (std::holds_alternative<std::monostate>(argument.constraints)) {
          return type;
        }

        Json result{{keys::kType, std::move(type)}};
        EncodeTypeConstraints(argument.constraints, result);
        return result;
      });

  return {{keys::kName, name}, {keys::kArguments, std::move(arguments)}};
}

Json EncodeSignature(const std::vector<PrimitiveType>& parameters) {
  return EncodeArray(parameters, PrimitiveName);
}

Json EncodeDeclaration(const DeclaredType& type) {
  Json result{
      {keys::kName, QualifiedName(type.namespace_segments, type.name)},
      {keys::kKind,
       type.is_external ? schema::kExternalKind : schema::kStructKind}};
  if (type.enumeration) {
    result[keys::kKind] = schema::kEnumKind;
    if (type.enumeration->is_flags) result[keys::kFlags] = true;
    result[keys::kUnderlying] = PrimitiveName(type.enumeration->underlying);

    result[keys::kMembers] =
        EncodeArray(type.enumeration->members, [](const EnumMember& member) {
          Json item{
              {keys::kName, member.name},
              {keys::kValue, EncodeLiteral(member.value)}};

          if (!member.alias.empty()) item[keys::kAlias] = member.alias;
          if (member.is_reserved) item[keys::kReserved] = true;

          return item;
        });

    return result;
  }

  if (!type.is_external) return result;
  if (type.is_sized) result[keys::kSized] = true;

  if (type.components) {
    result[keys::kComponents] = {
        {keys::kType, PrimitiveName(type.components->type)},
        {keys::kNames, type.components->names}};
  }

  result[keys::kParameters] = EncodeArray(
      type.type_parameters, [](const GenericParameter& parameter) -> Json {
        if (!parameter.value_type) {
          return {{keys::kName, parameter.name}, {keys::kKind, keys::kType}};
        }

        return {
            {keys::kName, parameter.name},
            {keys::kKind, keys::kValue},
            {keys::kType, PrimitiveName(*parameter.value_type)}};
      });

  result[keys::kConstructors] = EncodeArray(type.constructors, EncodeSignature);
  return result;
}

Json EncodeConstant(const DeclaredConstant& constant) {
  return {
      {keys::kName, QualifiedName(constant.namespace_segments, constant.name)},
      {keys::kType, EncodeTypeName(constant.type)}};
}

void EncodeMessage(Json& rule, const ConstraintMessage& message) {
  rule[keys::kMessage] = message.text;
  if (!message.key.empty()) rule[keys::kKey] = message.key;
}

Json EncodeRule(Json value, const ConstraintMessage& message) {
  if (message.text.empty()) return value;

  Json rule{{keys::kValue, value}};
  EncodeMessage(rule, message);
  return rule;
}

template <typename T>
Json EncodeConstraints(const NumericConstraints<T>& bounds) {
  auto result = Json::object();

  if (bounds.finite) {
    result[keys::kFinite] = EncodeRule(true, bounds.finite_message);
  }

  if (bounds.minimum) {
    result[bounds.exclusive_min ? keys::kExclusiveMin : keys::kMin] =
        EncodeRule(*bounds.minimum, bounds.minimum_message);
  }

  if (bounds.maximum) {
    result[bounds.exclusive_max ? keys::kExclusiveMax : keys::kMax] =
        EncodeRule(*bounds.maximum, bounds.maximum_message);
  }

  if (bounds.equal) {
    result[keys::kEqual] = EncodeRule(*bounds.equal, bounds.equal_message);
  }

  if (!bounds.exclusions.empty()) {
    auto values = Json::array();
    for (const auto& [value, message] : bounds.exclusions) {
      values.push_back(EncodeRule(value, message));
    }
    result[keys::kNotEqual] = std::move(values);
  }

  return result;
}

Json EncodeConstraints(const LengthConstraints& length) {
  auto result = Json::object();
  if (length.nonempty) {
    result[keys::kNonempty] = EncodeRule(true, length.nonempty_message);
  }

  if (length.max_length) {
    result[keys::kMaxLength] =
        EncodeRule(*length.max_length, length.max_length_message);
  }

  if (length.max_length_bytes) {
    result[keys::kMaxLengthBytes] =
        EncodeRule(*length.max_length_bytes, length.max_length_bytes_message);
  }

  return result;
}

void EncodeDefault(const DefaultValue& default_value, Json& result) {
  std::visit(
      [&](const auto& value) {
        using T = std::decay_t<decltype(value)>;

        if constexpr (std::is_same_v<T, DeclaredConstant>) {
          result[keys::kDefault] = {
              {keys::kConstant,
               QualifiedName(value.namespace_segments, value.name)}};
        } else if constexpr (std::is_same_v<T, ConstructorDefault>) {
          result[keys::kDefault] = {
              {keys::kConstructor,
               QualifiedName(value.type.namespace_segments, value.type.name)},
              {keys::kParameterTypes, EncodeSignature(value.parameter_types)},
              {keys::kArguments,
               EncodeArray(
                   value.arguments, EncodeLiteral<ConstructorArgument>)}};
        } else if constexpr (!std::is_same_v<T, std::monostate>) {
          result[keys::kDefault] = value;
        }
      },
      default_value);
}

Json EncodeRelation(const PropertyRelation& relation) {
  Json item{
      {keys::kRule, relation.kind->name}, {keys::kProperty, relation.other}};

  if (relation.IsConditional()) {
    item[keys::kEquals] = EncodeLiteral(relation.trigger);
    if (relation.ChecksEquality()) {
      item[keys::kExpected] = EncodeLiteral(relation.expected);
    }
  }

  if (!relation.message.text.empty()) {
    EncodeMessage(item, relation.message);
  }

  return item;
}

void EncodeTypeConstraints(const TypeConstraints& constraints, Json& result) {
  std::visit(
      [&](const auto& rules) {
        using T = std::decay_t<decltype(rules)>;

        if constexpr (!std::is_same_v<T, std::monostate>) {
          result[keys::kConstraints] = EncodeConstraints(rules);
        }
      },
      constraints);
}

Json EncodeCondition(const PropertyCondition& condition) {
  auto result = Json::object();
  if (condition.kind == ConditionKind::Comparison) {
    result[keys::kProperty] = condition.property;
    result[keys::kEquals] = EncodeLiteral(condition.value);
  } else {
    const auto* key{
        condition.kind == ConditionKind::All ? keys::kAll : keys::kAny};
    result[key] = EncodeArray(condition.operands, EncodeCondition);
  }
  if (condition.negated) result[keys::kNegated] = true;
  return result;
}

void EncodeRules(
    const TypeConstraints& constraints,
    const std::vector<PropertyRelation>& relations, Json& result) {
  EncodeTypeConstraints(constraints, result);
  if (!relations.empty()) {
    result[keys::kConstraints][keys::kRelations] =
        EncodeArray(relations, EncodeRelation);
  }
}

Json EncodeGuard(const ConditionalRules& group) {
  Json result{{keys::kCondition, EncodeCondition(group.condition)}};
  if (group.required) {
    result[keys::kRequired] = EncodeRule(true, *group.required);
  }
  EncodeRules(group.constraints, group.relations, result);
  return result;
}

Json EncodeProperty(const Property& property) {
  Json result{
      {keys::kName, property.name}, {keys::kType, EncodeType(property.type)}};

  if (!property.authoring.alias.empty()) {
    result[keys::kAlias] = property.authoring.alias;
  }

  if (!property.metadata.entries.empty()) {
    result[keys::kMetadata] = property.metadata.entries;
  }

  if (property.authoring.is_required) {
    result[keys::kRequired] = true;
  }

  EncodeDefault(property.default_value, result);
  EncodeRules(property.type.constraints, property.relations, result);
  if (!property.conditional.empty()) {
    result[keys::kConstraints][keys::kWhen] =
        EncodeArray(property.conditional, EncodeGuard);
  }
  return result;
}

Json EncodeStructures(const SemanticModel& model) {
  std::vector<const Structure*> declarations{};
  declarations.reserve(model.structures.size());

  for (const auto& structure : model.structures) {
    declarations.push_back(&structure);
  }

  // The C++ backend needs dependencies first.
  // The schema preserves the authored order, including ties in synthetic
  // models.
  std::ranges::stable_sort(declarations, {}, &Structure::declaration_index);

  auto types = EncodeArray(model.enums, EncodeDeclaration);

  for (const auto* structure : declarations) {
    Json type{
        {keys::kName, QualifiedName(model.namespace_segments, structure->name)},
        {keys::kKind, schema::kStructKind},
        {keys::kProperties,
         EncodeArray(structure->properties, EncodeProperty)}};

    if (!structure->metadata.entries.empty()) {
      type[keys::kMetadata] = structure->metadata.entries;
    }

    types.push_back(std::move(type));
  }

  return types;
}
}  // namespace

bool SchemaGenerator::OwnsOutput(std::string_view content) const {
  // Recognize our exact opening lines before replacing an existing file.
  // Stop before the version number so even an obsolete schema can be
  // regenerated.
  // ParseDocument checks the version when reading a schema.
  constexpr std::string_view kPrologue[]{
      "{\n  \"",   keys::kGeneratedBy,   "\": \"", schema::kGenerator,
      "\",\n  \"", keys::kFormatVersion, "\": "};

  for (const auto part : kPrologue) {
    if (!content.starts_with(part)) return false;
    content.remove_prefix(part.size());
  }

  return true;
}

bool SchemaGenerator::Generate(
    const SemanticModel& model, std::string_view, std::ostream& output,
    std::string& error) const {
  const Json schema{
      {keys::kGeneratedBy, schema::kGenerator},
      {keys::kFormatVersion, schema::kFormatVersion},
      {keys::kNamespace, QualifiedName(model.namespace_segments)},
      {keys::kImports, EncodeArray(model.imports, EncodeDeclaration)},
      {keys::kImportedConstants,
       EncodeArray(model.imported_constants, EncodeConstant)},
      {keys::kExternalTypes,
       EncodeArray(model.external_types, EncodeDeclaration)},
      {keys::kExternalConstants,
       EncodeArray(model.external_constants, EncodeConstant)},
      {keys::kTypes, EncodeStructures(model)}};

  output << schema.dump(2) << '\n';
  if (output) return true;

  error = "cannot write Prism schema";
  return false;
}
}  // namespace prism
