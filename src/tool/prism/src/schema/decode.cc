// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Header. /////////////////////////////////////////////////////////////////////
#include "decode.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>
////////////////////////////////////////////////////////////////////////////////

#include "prism/ascii.h"
#include "prism/concatenate.h"
#include "prism/schema/format.h"

namespace prism {
namespace schema {
namespace detail {
namespace {
PrimitiveType DecodePrimitive(const Json& value) {
  PrimitiveType type{};
  if (!ResolvePrimitive(Text(value), type)) {
    throw std::runtime_error(Concatenate("unknown primitive ", Text(value)));
  }

  return type;
}

Signature DecodeSignature(const Json& parameters) {
  Signature result{};

  for (const auto& parameter : parameters.get_ref<const Json::array_t&>()) {
    result.push_back(DecodePrimitive(parameter));
  }

  return result;
}
}  // namespace

PrimitiveValue DecodeLiteral(const Json& value, PrimitiveType type) {
  if (type == PrimitiveType::kBool && value.is_boolean()) {
    return value.get<bool>();
  }

  if (value.is_number_unsigned()) {
    const auto number{value.get<std::uint64_t>()};
    if (!CanRepresentInteger(type, number)) {
      throw std::runtime_error("integer out of range");
    }

    if (IsUnsignedInteger(type)) return number;
    if (IsSignedInteger(type)) return static_cast<std::int64_t>(number);
  } else if (value.is_number_integer()) {
    const auto number{value.get<std::int64_t>()};
    const auto magnitude{std::uint64_t{0} - static_cast<std::uint64_t>(number)};
    if (!CanRepresentNegativeInteger(type, magnitude)) {
      throw std::runtime_error("integer out of range");
    }

    if (IsSignedInteger(type)) return number;
  }

  if (value.is_number() && IsFloatingPoint(type)) {
    const auto number{value.get<double>()};
    if (type == PrimitiveType::kF64) return number;

    if (std::abs(number) <= std::numeric_limits<float>::max()) {
      const auto narrowed{static_cast<float>(number)};
      if (number == 0 || narrowed != 0) return narrowed;
    }
  }

  throw std::runtime_error(
      Concatenate("invalid literal for ", PrimitiveName(type)));
}

namespace {
TypeReference DecodeArgument(
    const Json& value, const GenericParameter& parameter,
    const Registry& registry) {
  if (!parameter.value_type) {
    return DecodeReference(value, registry);
  }

  const auto type{*parameter.value_type};
  if (DecodePrimitive(value.at(keys::kType)) != type) {
    throw std::runtime_error("incorrect generic value type");
  }

  TypeReference argument{.definition = registry.FindType(PrimitiveName(type))};
  const auto literal{DecodeLiteral(value.at(keys::kValue), type)};

  if (IsSignedInteger(type)) {
    argument.value = std::get<std::int64_t>(literal);
  } else {
    argument.value = std::get<std::uint64_t>(literal);
  }

  return argument;
}
}  // namespace

Json ParseJson(std::string_view text, std::size_t remaining) {
  // Bound recursive generic references and reject duplicate keys before the
  // JSON parser can silently replace an earlier declaration.
  constexpr int kMaxDepth{256};
  std::vector<std::set<std::string>> keys{};
  return Json::parse(
      text, [&](int depth, Json::parse_event_t event, Json& value) {
        if (depth > kMaxDepth) {
          throw std::runtime_error("excessive JSON nesting");
        }

        if (event == Json::parse_event_t::object_start ||
            event == Json::parse_event_t::array_start ||
            event == Json::parse_event_t::value) {
          if (!remaining) {
            throw std::runtime_error("value limit exceeded");
          }

          --remaining;
        }

        if (event == Json::parse_event_t::object_start) keys.emplace_back();
        if (event == Json::parse_event_t::object_end) keys.pop_back();

        if (event == Json::parse_event_t::key &&
            !keys.back().insert(Text(value)).second) {
          throw std::runtime_error(Concatenate("duplicate key ", Text(value)));
        }

        return true;
      });
}

Json ParseDocument(std::string_view text) {
  auto document = ParseJson(text);
  const auto& version{document.at(keys::kFormatVersion)};
  if (document.at(keys::kGeneratedBy) != kGenerator ||
      !version.is_number_unsigned() ||
      version != kFormatVersion) {
    throw std::runtime_error("unsupported Prism schema format");
  }

  return document;
}

const Json::array_t& Array(const Json& object, const char* key) {
  return object.at(key).get_ref<const Json::array_t&>();
}

const std::string& Text(const Json& value) {
  return value.get_ref<const std::string&>();
}

void ValidateIdentifier(std::string_view name, bool allow_primitive) {
  PrimitiveType primitive{};
  if (!ascii::IsIdentifier(name) ||
      (!allow_primitive && ResolvePrimitive(name, primitive))) {
    throw std::runtime_error(Concatenate("invalid identifier '", name, "'"));
  }
}

void DecodeEnum(const Json& declaration, Type& type) {
  auto& definition{type.enumeration.emplace()};
  definition.underlying = DecodePrimitive(declaration.at(keys::kUnderlying));
  if (!IsSignedInteger(definition.underlying) &&
      !IsUnsignedInteger(definition.underlying)) {
    throw std::runtime_error("invalid enum storage type");
  }

  for (const auto& item : Array(declaration, keys::kMembers)) {
    EnumMember member{
        .name = Text(item.at(keys::kName)),
    };

    ValidateIdentifier(member.name, true);

    if (item.contains(keys::kAlias)) {
      member.alias = Text(item.at(keys::kAlias));
      if (!PropertyAuthoring::IsValidAlias(member.alias)) {
        throw std::runtime_error("invalid enum alias");
      }
    }

    member.is_reserved = item.value(keys::kReserved, false);
    member.value = DecodeLiteral(item.at(keys::kValue), definition.underlying);

    if (!definition.CanAdd(member)) {
      throw std::runtime_error("conflicting enum name, alias or value");
    }

    definition.members.push_back(std::move(member));
  }

  if (!definition.DefaultMember()) {
    throw std::runtime_error("enum needs a non-reserved member");
  }
}

void vv(const Json& declaration, Type& type) {
  type.is_sized = declaration.value(keys::kSized, false);
  std::set<std::string> names{};

  for (const auto& parameter : Array(declaration, keys::kParameters)) {
    const auto& name{Text(parameter.at(keys::kName))};
    ValidateIdentifier(name);
    if (!names.insert(name).second) {
      throw std::runtime_error(Concatenate("duplicate parameter ", name));
    }

    GenericParameter entry{
        .name = name,
    };

    const auto& kind{Text(parameter.at(keys::kKind))};
    if (kind == keys::kValue) {
      const auto primitive{DecodePrimitive(parameter.at(keys::kType))};
      if (!IsSignedInteger(primitive) && !IsUnsignedInteger(primitive)) {
        throw std::runtime_error("generic value must have integer type");
      }

      entry.value_type = primitive;
    } else if (kind != keys::kType) {
      throw std::runtime_error(Concatenate("invalid parameter kind ", kind));
    }

    type.parameters.push_back(std::move(entry));
  }

  if (declaration.contains(keys::kComponents)) {
    const auto& layout{declaration.at(keys::kComponents)};
    auto& components{type.components.emplace()};
    components.type = DecodePrimitive(layout.at(keys::kType));

    if (!IsNumericType(components.type) ||
        type.is_sized ||
        !type.parameters.empty()) {
      throw std::runtime_error("invalid component declaration");
    }

    for (const auto& member : Array(layout, keys::kNames)) {
      const auto& name{Text(member)};
      ValidateIdentifier(name, true);

      if (!names.insert(name).second) {
        throw std::runtime_error("duplicate component name");
      }

      components.names.push_back(name);
    }

    if (components.names.empty()) {
      throw std::runtime_error("missing components");
    }
  }

  for (const auto& signature : Array(declaration, keys::kConstructors)) {
    if (!type.parameters.empty()) {
      throw std::runtime_error("generic constructor");
    }

    auto parameters = DecodeSignature(signature);
    if (std::ranges::find(type.constructors, parameters) ==
        type.constructors.end()) {
      type.constructors.push_back(std::move(parameters));
      continue;
    }

    throw std::runtime_error("duplicate constructor signature");
  }
}

TypeReference DecodeReference(const Json& value, const Registry& registry) {
  const auto& name{Text(value.is_object() ? value.at(keys::kName) : value)};
  const auto* type{registry.FindType(name)};
  if (!type) {
    throw std::runtime_error(Concatenate("unknown type ", name));
  }

  TypeReference result{.definition = type};

  if (value.is_string() && type->parameters.empty()) {
    return result;
  }

  if (!value.is_object() ||
      type->parameters.empty() ||
      Array(value, keys::kArguments).size() != type->parameters.size()) {
    throw std::runtime_error(
        Concatenate("incorrect generic arguments for ", name));
  }

  const auto& arguments{Array(value, keys::kArguments)};

  for (std::size_t i{0}; i < arguments.size(); ++i) {
    result.arguments.push_back(
        DecodeArgument(arguments[i], type->parameters[i], registry));
  }

  return result;
}

Default DecodeDefault(
    const Json& value, const Type& type, const Registry& registry) {
  if (type.enumeration) {
    const auto number{DecodeLiteral(value, type.enumeration->underlying)};

    if (!type.enumeration->FindValue(number)) {
      throw std::runtime_error("invalid enum default");
    }

    return number;
  }

  if (value.contains(keys::kConstant)) {
    const auto& name{Text(value.at(keys::kConstant))};
    const auto* constant{registry.FindConstant(name)};

    if (value.size() != 1 || !constant || constant->type != &type) {
      throw std::runtime_error(
          Concatenate("unknown or incompatible constant ", name));
    }

    return constant;
  }

  if (type.primitive) return DecodeLiteral(value, *type.primitive);

  Constructor result{};

  if (value.at(keys::kConstructor) != type.name) {
    throw std::runtime_error("incorrect constructor type");
  }

  result.parameter_types = DecodeSignature(value.at(keys::kParameterTypes));
  const auto& arguments{Array(value, keys::kArguments)};

  if (std::ranges::find(type.constructors, result.parameter_types) ==
          type.constructors.end() ||
      result.parameter_types.size() != arguments.size()) {
    throw std::runtime_error("invalid constructor signature");
  }

  for (std::size_t i{0}; i < arguments.size(); ++i) {
    result.arguments.push_back(
        DecodeLiteral(arguments[i], result.parameter_types[i]));
  }

  return result;
}
}  // namespace detail
}  // namespace schema
}  // namespace prism
