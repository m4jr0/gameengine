// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SRC_SCHEMA_DECODE_H_
#define PRISM_SRC_SCHEMA_DECODE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <nlohmann/json.hpp>
////////////////////////////////////////////////////////////////////////////////

#include "prism/schema/registry.h"

namespace prism::schema::detail {
using Json = nlohmann::json;

[[nodiscard]] Json ParseDocument(std::string_view text);
[[nodiscard]] const Json::array_t& Array(const Json& object, const char* key);
[[nodiscard]] const std::string& Text(const Json& value);
void ValidateIdentifier(std::string_view name, bool allow_primitive = false);
void DecodeExternal(const Json& declaration, Type& type);
[[nodiscard]] TypeReference DecodeReference(
    const Json& value, const Registry& registry);
[[nodiscard]] Default DecodeDefault(
    const Json& value, const Type& type, const Registry& registry);
}  // namespace prism::schema::detail

#endif  // PRISM_SRC_SCHEMA_DECODE_H_
