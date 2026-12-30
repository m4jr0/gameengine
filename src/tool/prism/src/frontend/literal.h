// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_LITERAL_H_
#define PRISM_FRONTEND_LITERAL_H_

// External. ///////////////////////////////////////////////////////////////////
#include <optional>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/model.h"

namespace prism {
namespace semantic_detail {
[[nodiscard]] std::optional<PrimitiveValue> GetLiteral(
    const DefaultValue& value);
bool ParseInteger(
    std::string_view spelling, PrimitiveType type, DefaultValue& value);
bool AnalyzeDefault(
    std::string_view spelling, PrimitiveType type, DefaultValue& value);
}  // namespace semantic_detail
}  // namespace prism

#endif  // PRISM_FRONTEND_LITERAL_H_
