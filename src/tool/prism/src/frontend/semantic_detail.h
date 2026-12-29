// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_SEMANTIC_DETAIL_H_
#define PRISM_FRONTEND_SEMANTIC_DETAIL_H_

// External. ///////////////////////////////////////////////////////////////////
#include <optional>
#include <string_view>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/ast.h"
#include "prism/frontend/diagnostic.h"
#include "prism/semantic/model.h"

namespace prism {
namespace semantic_detail {
inline bool ReportError(std::vector<Diagnostic>& diagnostics, SourceSpan span,
                        const char* message) {
  diagnostics.push_back({.span = span, .message = message});
  return false;
}

[[nodiscard]] std::optional<PrimitiveValue> GetLiteral(const DefaultValue& value);
bool ParseInteger(std::string_view spelling, PrimitiveType type,
                  DefaultValue& value);
bool AnalyzeDefault(std::string_view spelling, PrimitiveType type,
                    DefaultValue& value);
bool AnalyzeRelationships(
    const StructureDeclaration& declaration, Structure& record,
    std::vector<Diagnostic>& diagnostics);
bool AnalyzeConstraints(const PropertyDeclaration& field, Property& property,
                        std::vector<Diagnostic>& diagnostics);
}  // namespace semantic_detail
}  // namespace prism

#endif  // PRISM_FRONTEND_SEMANTIC_DETAIL_H_
