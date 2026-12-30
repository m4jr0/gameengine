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

Json EncodeType(const Type& type) {
  if (const auto* primitive{std::get_if<PrimitiveType>(&type)}) {
    return PrimitiveName(*primitive);
  }

  const auto& declared{std::get<DeclaredType>(type)};
  const auto name{QualifiedName(declared.namespace_segments, declared.name)};
  if (declared.type_arguments.empty()) return name;

  auto arguments = EncodeArray(
      declared.type_arguments, [](const TypeArgument& argument) -> Json {
        if (!argument.value) return EncodeType(argument.type);
        return {
            {"type", EncodeType(argument.type)},
            {"value", EncodeLiteral(*argument.value)}};
      });

  return {{"name", name}, {"arguments", std::move(arguments)}};
}

Json EncodeSignature(const std::vector<PrimitiveType>& parameters) {
  return EncodeArray(parameters, PrimitiveName);
}

Json EncodeDeclaration(const DeclaredType& type) {
  Json result{
      {"name", QualifiedName(type.namespace_segments, type.name)},
      {"kind", type.is_external ? "external" : "struct"}};
  if (type.enumeration) {
    result["kind"] = "enum";
    result["underlying"] = PrimitiveName(type.enumeration->underlying);

    result["members"] =
        EncodeArray(type.enumeration->members, [](const EnumMember& member) {
          Json item{
              {"name", member.name}, {"value", EncodeLiteral(member.value)}};

          if (!member.alias.empty()) item["alias"] = member.alias;
          if (member.is_reserved) item["reserved"] = true;

          return item;
        });

    return result;
  }

  if (!type.is_external) return result;
  if (type.is_sized) result["sized"] = true;

  if (type.components) {
    result["components"] = {
        {"type", PrimitiveName(type.components->type)},
        {"names", type.components->names}};
  }

  result["parameters"] = EncodeArray(
      type.type_parameters, [](const GenericParameter& parameter) -> Json {
        if (!parameter.value_type) {
          return {{"name", parameter.name}, {"kind", "type"}};
        }

        return {
            {"name", parameter.name},
            {"kind", "value"},
            {"type", PrimitiveName(*parameter.value_type)}};
      });

  result["constructors"] = EncodeArray(type.constructors, EncodeSignature);
  return result;
}

Json EncodeConstant(const DeclaredConstant& constant) {
  return {
      {"name", QualifiedName(constant.namespace_segments, constant.name)},
      {"type", EncodeType(constant.type)}};
}

void EncodeMessage(Json& rule, const ConstraintMessage& message) {
  rule["message"] = message.text;
  if (!message.key.empty()) rule["key"] = message.key;
}

Json EncodeRule(Json value, const ConstraintMessage& message) {
  if (message.text.empty()) return value;

  Json rule{{"value", value}};
  EncodeMessage(rule, message);
  return rule;
}

template <typename T>
Json EncodeConstraints(const NumericConstraints<T>& bounds) {
  auto result = Json::object();

  if (bounds.finite) {
    result["finite"] = EncodeRule(true, bounds.finite_message);
  }

  if (bounds.minimum) {
    result[bounds.exclusive_min ? "exclusive_min" : "min"] =
        EncodeRule(*bounds.minimum, bounds.minimum_message);
  }

  if (bounds.maximum) {
    result[bounds.exclusive_max ? "exclusive_max" : "max"] =
        EncodeRule(*bounds.maximum, bounds.maximum_message);
  }

  return result;
}

Json EncodeConstraints(const LengthConstraints& length) {
  auto result = Json::object();
  if (length.nonempty) {
    result["nonempty"] = EncodeRule(true, length.nonempty_message);
  }

  if (length.max_length) {
    result["max_length"] =
        EncodeRule(*length.max_length, length.max_length_message);
  }

  return result;
}

Json EncodeProperty(const Property& property) {
  Json result{{"name", property.name}, {"type", EncodeType(property.type)}};

  if (!property.authoring.alias.empty()) {
    result["alias"] = property.authoring.alias;
  }

  if (!property.metadata.entries.empty()) {
    result["metadata"] = property.metadata.entries;
  }

  if (property.authoring.is_required) {
    result["required"] = true;
  }

  std::visit(
      [&](const auto& value) {
        using T = std::decay_t<decltype(value)>;

        if constexpr (std::is_same_v<T, DeclaredConstant>) {
          result["default"] = {
              {"constant",
               QualifiedName(value.namespace_segments, value.name)}};
        } else if constexpr (std::is_same_v<T, ConstructorDefault>) {
          result["default"] = {
              {"constructor",
               QualifiedName(value.type.namespace_segments, value.type.name)},
              {"parameter_types", EncodeSignature(value.parameter_types)},
              {"arguments",
               EncodeArray(
                   value.arguments, EncodeLiteral<ConstructorArgument>)}};
        } else if constexpr (!std::is_same_v<T, std::monostate>) {
          result["default"] = value;
        }
      },
      property.default_value);

  std::visit(
      [&](const auto& rules) {
        using T = std::decay_t<decltype(rules)>;

        if constexpr (!std::is_same_v<T, std::monostate>) {
          result["constraints"] = EncodeConstraints(rules);
        }
      },
      property.constraints);

  if (!property.relations.empty()) {
    result["constraints"]["relations"] =
        EncodeArray(property.relations, [](const PropertyRelation& relation) {
          Json item{
              {"rule", relation.kind->name}, {"property", relation.other}};

          if (relation.IsConditional()) {
            item["equals"] = EncodeLiteral(relation.trigger);
          }

          if (!relation.message.text.empty()) {
            EncodeMessage(item, relation.message);
          }

          return item;
        });
  }

  return result;
}

Json EncodeStructures(const SemanticModel& model) {
  std::vector<const Structure*> declarations{};
  declarations.reserve(model.structures.size());

  for (const auto& structure : model.structures) {
    declarations.push_back(&structure);
  }

  std::stable_sort(
      declarations.begin(), declarations.end(),
      [](const Structure* a, const Structure* b) {
        return a->declaration_index < b->declaration_index;
      });

  auto types = EncodeArray(model.enums, EncodeDeclaration);

  for (const auto* structure : declarations) {
    Json type{
        {"name", QualifiedName(model.namespace_segments, structure->name)},
        {"kind", "struct"},
        {"properties", EncodeArray(structure->properties, EncodeProperty)}};

    if (!structure->metadata.entries.empty()) {
      type["metadata"] = structure->metadata.entries;
    }

    types.push_back(std::move(type));
  }

  return types;
}
}  // namespace

bool SchemaGenerator::OwnsOutput(std::string_view content) const {
  // Match the canonical prologue independently of the schema version so prismc
  // can regenerate outputs from earlier compiler builds.
  constexpr std::string_view kPrefix{"{\n  \"generated_by\": \""};
  if (!content.starts_with(kPrefix)) return false;

  content.remove_prefix(kPrefix.size());

  constexpr std::string_view kName{schema::kGenerator};
  return content.starts_with(kName) &&
         content.substr(kName.size())
             .starts_with("\",\n  \"format_version\": ");
}

bool SchemaGenerator::Generate(
    const SemanticModel& model, std::string_view, std::ostream& output,
    std::string& error) const {
  const Json schema{
      {"generated_by", schema::kGenerator},
      {"format_version", schema::kFormatVersion},
      {"namespace", QualifiedName(model.namespace_segments)},
      {"imports", EncodeArray(model.imports, EncodeDeclaration)},
      {"imported_constants",
       EncodeArray(model.imported_constants, EncodeConstant)},
      {"external_types", EncodeArray(model.external_types, EncodeDeclaration)},
      {"external_constants",
       EncodeArray(model.external_constants, EncodeConstant)},
      {"types", EncodeStructures(model)}};

  output << schema.dump(2) << '\n';
  if (output) return true;

  error = "cannot write Prism schema";
  return false;
}
}  // namespace prism
