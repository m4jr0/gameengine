// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_PROPERTY_CONSTRAINTS_H_
#define PRISM_FRONTEND_PROPERTY_CONSTRAINTS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/ast.h"
#include "prism/frontend/diagnostic.h"
#include "prism/semantic/model.h"

namespace prism {
namespace semantic_detail {
bool ApplyGuardedConstraint(
    const ConstraintAnnotation& annotation, const TypeReference& type,
    TypeConstraints& constraints, std::vector<Diagnostic>& diagnostics);

bool AcceptsDefault(
    const TypeConstraints& constraints, const DefaultValue& value);

bool AnalyzeTypeConstraints(
    const TypeExpression& expression, TypeReference& reference,
    std::vector<Diagnostic>& diagnostics);
}  // namespace semantic_detail
}  // namespace prism

#endif  // PRISM_FRONTEND_PROPERTY_CONSTRAINTS_H_
