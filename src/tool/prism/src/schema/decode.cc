// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Header. /////////////////////////////////////////////////////////////////////
#include "decode.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "prism/ascii.h"
#include "prism/concatenate.h"
#include "prism/schema/format.h"

namespace prism {
namespace schema {
namespace detail {
namespace {
// Limit JSON syntax nesting in both schema documents and authored values.
// ValueCodec::max_depth separately limits traversal of decoded values.
constexpr int kMaxJsonDepth{256};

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

[[noreturn]] void InvalidLiteral(PrimitiveType type) {
  throw std::runtime_error(
      Concatenate("invalid literal for ", PrimitiveName(type)));
}

PrimitiveValue DecodeBooleanLiteral(const Json& value, PrimitiveType type) {
  if (type != PrimitiveType::kBool) InvalidLiteral(type);
  return value.get<bool>();
}

PrimitiveValue DecodeFloatingLiteral(double number, PrimitiveType type) {
  if (type == PrimitiveType::kF64) return number;

  if (type != PrimitiveType::kF32 ||
      !std::isfinite(number) ||
      std::abs(number) > std::numeric_limits<float>::max()) {
    InvalidLiteral(type);
  }

  // Keep subnormals such as 1e-40. Reject values such as 1e-50 that would
  // silently become zero when narrowed from f64 to f32.
  const auto narrowed{static_cast<float>(number)};
  if (number != 0 && narrowed == 0) {
    InvalidLiteral(type);
  }

  return narrowed;
}

PrimitiveValue DecodeUnsignedLiteral(std::uint64_t number, PrimitiveType type) {
  // Check integer precision before converting to double. Otherwise a u64
  // literal may already have lost its low bits by the time we check it.
  if (!CanRepresentInteger(type, number)) {
    throw std::runtime_error("integer out of range");
  }

  if (IsUnsignedInteger(type)) return number;
  if (IsSignedInteger(type)) return static_cast<std::int64_t>(number);
  return DecodeFloatingLiteral(static_cast<double>(number), type);
}

PrimitiveValue DecodeSignedLiteral(std::int64_t number, PrimitiveType type) {
  // Tools can build JSON directly, storing a nonnegative value as signed.
  if (number >= 0) {
    return DecodeUnsignedLiteral(static_cast<std::uint64_t>(number), type);
  }

  // Compute the magnitude in unsigned arithmetic, including for INT64_MIN.
  const auto magnitude{std::uint64_t{0} - static_cast<std::uint64_t>(number)};
  if (!CanRepresentNegativeInteger(type, magnitude)) {
    throw std::runtime_error("integer out of range");
  }

  if (IsSignedInteger(type)) return number;
  return DecodeFloatingLiteral(static_cast<double>(number), type);
}
}  // namespace

PrimitiveValue DecodeLiteral(const Json& value, PrimitiveType type) {
  // Dispatch on the JSON representation. The Prism target type determines
  // which conversions are permitted and which variant alternative to return.
  switch (value.type()) {
    case Json::value_t::boolean:
      return DecodeBooleanLiteral(value, type);
    case Json::value_t::number_unsigned:
      return DecodeUnsignedLiteral(value.get<std::uint64_t>(), type);
    case Json::value_t::number_integer:
      return DecodeSignedLiteral(value.get<std::int64_t>(), type);
    case Json::value_t::number_float:
      return DecodeFloatingLiteral(value.get<double>(), type);
    default:
      InvalidLiteral(type);
  }
}

namespace {
TypeReference DecodeArgument(
    const Json& value, const GenericParameter& parameter,
    const Registry& registry) {
  if (!parameter.value_type) {
    if (!value.contains(keys::kConstraints)) {
      return DecodeReference(value, registry);
    }

    const auto& rules{value.at(keys::kConstraints)};
    if (value.size() != 2 ||
        rules.contains(keys::kRelations) ||
        rules.contains(keys::kWhen)) {
      throw std::runtime_error("invalid constraints on type argument");
    }

    auto argument{DecodeReference(value.at(keys::kType), registry)};
    argument.constraints = DecodeConstraints(rules, *argument.definition);
    return argument;
  }

  if (value.size() != 2) {
    throw std::runtime_error("invalid integer argument");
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
  std::vector<std::set<std::string>> keys{};
  return Json::parse(
      text, [&](int depth, Json::parse_event_t event, Json& value) {
        if (depth > kMaxJsonDepth) {
          throw std::runtime_error("excessive JSON nesting");
        }

        if (event == Json::parse_event_t::object_start ||
            event == Json::parse_event_t::array_start ||
            event == Json::parse_event_t::value) {
          if (remaining == 0) {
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
  if (!value.is_string()) throw std::runtime_error("expected a string");
  return value.get_ref<const std::string&>();
}

void ValidateIdentifier(std::string_view name, bool allow_primitive) {
  PrimitiveType primitive{};
  if (!ascii::IsIdentifier(name) ||
      (!allow_primitive && ResolvePrimitive(name, primitive))) {
    throw std::runtime_error(Concatenate("invalid identifier '", name, "'"));
  }
}

namespace {
PrimitiveType DecodeIntegerType(const Json& value, const char* error) {
  const auto type{DecodePrimitive(value)};
  if (!IsSignedInteger(type) && !IsUnsignedInteger(type)) {
    throw std::runtime_error(error);
  }

  return type;
}

EnumMember DecodeEnumMember(const Json& item, PrimitiveType underlying) {
  EnumMember member{.name = Text(item.at(keys::kName))};
  ValidateIdentifier(member.name, true);

  if (item.contains(keys::kAlias)) {
    member.alias = Text(item.at(keys::kAlias));
    if (!PropertyAuthoring::IsValidAlias(member.alias)) {
      throw std::runtime_error("invalid enum alias");
    }
  }

  member.is_reserved = item.value(keys::kReserved, false);
  member.value = DecodeLiteral(item.at(keys::kValue), underlying);
  return member;
}

void DecodeParameters(const Json& declaration, Type& type) {
  std::set<std::string> names{};

  for (const auto& parameter : Array(declaration, keys::kParameters)) {
    const auto& name{Text(parameter.at(keys::kName))};
    ValidateIdentifier(name);
    if (!names.insert(name).second) {
      throw std::runtime_error(Concatenate("duplicate parameter ", name));
    }

    GenericParameter entry{.name = name};

    const auto& kind{Text(parameter.at(keys::kKind))};
    if (kind == keys::kValue) {
      entry.value_type = DecodeIntegerType(
          parameter.at(keys::kType), "generic value must have integer type");
    } else if (kind != keys::kType) {
      throw std::runtime_error(Concatenate("invalid parameter kind ", kind));
    }

    type.parameters.push_back(std::move(entry));
  }
}

void DecodeComponents(const Json& layout, Type& type) {
  auto& components{type.components.emplace()};
  components.type = DecodePrimitive(layout.at(keys::kType));
  if (!IsNumericType(components.type) ||
      type.is_sized ||
      !type.parameters.empty()) {
    throw std::runtime_error("invalid component declaration");
  }

  std::set<std::string> names{};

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

bool HasConstructor(const Type& type, const Signature& parameters) {
  return std::ranges::find(type.constructors, parameters) !=
         type.constructors.end();
}

void DecodeConstructors(const Json& declaration, Type& type) {
  for (const auto& signature : Array(declaration, keys::kConstructors)) {
    if (!type.parameters.empty()) {
      throw std::runtime_error("generic constructor");
    }

    auto parameters{DecodeSignature(signature)};
    if (HasConstructor(type, parameters)) {
      throw std::runtime_error("duplicate constructor signature");
    }

    type.constructors.push_back(std::move(parameters));
  }
}
}  // namespace

void DecodeEnum(const Json& declaration, Type& type) {
  auto& definition{type.enumeration.emplace()};
  definition.is_flags = declaration.value(keys::kFlags, false);
  definition.underlying = DecodeIntegerType(
      declaration.at(keys::kUnderlying), "invalid enum storage type");

  for (const auto& item : Array(declaration, keys::kMembers)) {
    auto member{DecodeEnumMember(item, definition.underlying)};
    if (!definition.CanAdd(member)) {
      throw std::runtime_error(
          "invalid or conflicting enum name, alias or value");
    }

    definition.members.push_back(std::move(member));
  }

  if (!definition.HasValidCombinations()) {
    throw std::runtime_error(
        "flag combination uses reserved or undeclared bits");
  }

  if (!definition.DefaultMember()) {
    throw std::runtime_error("enum needs a non-reserved member");
  }
}

void DecodeExternal(const Json& declaration, Type& type) {
  type.is_sized = declaration.value(keys::kSized, false);
  DecodeParameters(declaration, type);

  if (declaration.contains(keys::kComponents)) {
    DecodeComponents(declaration.at(keys::kComponents), type);
  }

  DecodeConstructors(declaration, type);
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
      value.size() != 2 ||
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

namespace {
PrimitiveValue DecodeEnumDefault(
    const Json& value, const Enumeration& enumeration) {
  const auto number{DecodeLiteral(value, enumeration.underlying)};
  if (!enumeration.FindValue(number)) {
    throw std::runtime_error("invalid enum default");
  }

  return number;
}

const Constant* DecodeConstantDefault(
    const Json& value, const Type& type, const Registry& registry) {
  const auto& name{Text(value.at(keys::kConstant))};
  const auto* constant{registry.FindConstant(name)};
  if (value.size() != 1 || !constant || constant->type != &type) {
    throw std::runtime_error(
        Concatenate("unknown or incompatible constant ", name));
  }

  return constant;
}

Constructor DecodeConstructorDefault(const Json& value, const Type& type) {
  if (value.at(keys::kConstructor) != type.name) {
    throw std::runtime_error("incorrect constructor type");
  }

  Constructor result{};
  result.parameter_types = DecodeSignature(value.at(keys::kParameterTypes));
  const auto& arguments{Array(value, keys::kArguments)};

  if (!HasConstructor(type, result.parameter_types) ||
      result.parameter_types.size() != arguments.size()) {
    throw std::runtime_error("invalid constructor signature");
  }

  result.arguments.reserve(arguments.size());
  for (std::size_t i{0}; i < arguments.size(); ++i) {
    result.arguments.push_back(
        DecodeLiteral(arguments[i], result.parameter_types[i]));
  }

  return result;
}
}  // namespace

Default DecodeDefault(
    const Json& value, const Type& type, const Registry& registry) {
  if (type.enumeration) {
    return DecodeEnumDefault(value, *type.enumeration);
  }

  if (value.contains(keys::kConstant)) {
    return DecodeConstantDefault(value, type, registry);
  }

  if (type.primitive) return DecodeLiteral(value, *type.primitive);
  return DecodeConstructorDefault(value, type);
}
}  // namespace detail
}  // namespace schema
}  // namespace prism
