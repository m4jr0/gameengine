// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_PROPERTY_RELATIONSHIPS_H_
#define PRISM_FRONTEND_PROPERTY_RELATIONSHIPS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/ast.h"
#include "prism/frontend/diagnostic.h"
#include "prism/semantic/model.h"

namespace prism {
namespace semantic_detail {
bool AnalyzeRelationships(
    const StructureDeclaration& declaration, Structure& record,
    std::vector<Diagnostic>& diagnostics);
}  // namespace semantic_detail
}  // namespace prism

#endif  // PRISM_FRONTEND_PROPERTY_RELATIONSHIPS_H_
