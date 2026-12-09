// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_DIAGNOSTIC_H_
#define PRISM_FRONTEND_DIAGNOSTIC_H_

#include "prism/frontend/source_location.h"

namespace prism {
struct Diagnostic {
  SourceSpan span{};
  const char* message{nullptr};
};
}  // namespace prism

#endif  // PRISM_FRONTEND_DIAGNOSTIC_H_
