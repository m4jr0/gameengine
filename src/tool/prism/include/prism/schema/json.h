// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SCHEMA_JSON_H_
#define PRISM_SCHEMA_JSON_H_

// External. ///////////////////////////////////////////////////////////////////
#include <nlohmann/json_fwd.hpp>
////////////////////////////////////////////////////////////////////////////////

#include "prism/schema/value.h"

namespace prism {
namespace schema {
// For tools that already parsed and bounded the containing document.
[[nodiscard]] bool ParseJsonValue(
    const ValueCodec& codec, const Type& type, const nlohmann::json& json,
    Value& output, std::string& error,
    ValidationDiagnostic* diagnostic = nullptr);
}  // namespace schema
}  // namespace prism

#endif  // PRISM_SCHEMA_JSON_H_
