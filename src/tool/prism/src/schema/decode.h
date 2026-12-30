// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SRC_SCHEMA_DECODE_H_
#define PRISM_SRC_SCHEMA_DECODE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
////////////////////////////////////////////////////////////////////////////////

#include "prism/schema/registry.h"
#include "prism/validation.h"

namespace prism {
namespace schema {
namespace detail {
using Json = nlohmann::json;

struct ConstraintError final : std::runtime_error {
  ConstraintError(Violation failure, const ConstraintMessage& message);
  Violation violation;
};

[[nodiscard]] Json ParseJson(
    std::string_view text,
    std::size_t remaining = std::numeric_limits<std::size_t>::max());

[[nodiscard]] PrimitiveValue DecodeLiteral(
    const Json& value, PrimitiveType type);

[[nodiscard]] Json ParseDocument(std::string_view text);

[[nodiscard]] const Json::array_t& Array(const Json& object, const char* key);
[[nodiscard]] const std::string& Text(const Json& value);

void ValidateIdentifier(std::string_view name, bool allow_primitive = false);

[[nodiscard]] PropertyConstraints DecodeConstraints(
    const Json& rules, const Type& type);
void DecodeRelationships(
    const Json& rules, const Type& record, Property& field);

void CheckNumeric(
    const PropertyConstraints& rules, const PrimitiveValue& value);

void DecodeEnum(const Json& declaration, Type& type);
void DecodeExternal(const Json& declaration, Type& type);
[[nodiscard]] TypeReference DecodeReference(
    const Json& value, const Registry& registry);
[[nodiscard]] Default DecodeDefault(
    const Json& value, const Type& type, const Registry& registry);
}  // namespace detail
}  // namespace schema
}  // namespace prism

#endif  // PRISM_SRC_SCHEMA_DECODE_H_
