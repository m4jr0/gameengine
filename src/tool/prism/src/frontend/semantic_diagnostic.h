// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_SEMANTIC_DIAGNOSTIC_H_
#define PRISM_FRONTEND_SEMANTIC_DIAGNOSTIC_H_

// External. ///////////////////////////////////////////////////////////////////
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/diagnostic.h"

namespace prism {
namespace semantic_detail {
inline bool ReportError(
    std::vector<Diagnostic>& diagnostics, SourceSpan span,
    const char* message) {
  diagnostics.push_back({.span = span, .message = message});
  return false;
}
}  // namespace semantic_detail
}  // namespace prism

#endif  // PRISM_FRONTEND_SEMANTIC_DIAGNOSTIC_H_
