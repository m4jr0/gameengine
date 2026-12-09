#ifndef PRISM_FRONTEND_DIAGNOSTIC_H_
#define PRISM_FRONTEND_DIAGNOSTIC_H_

#include "prism/frontend/source_location.h"

namespace prism {
struct Diagnostic {
  SourceSpan span;
  const char* message{nullptr};
};
}  // namespace prism

#endif  // PRISM_FRONTEND_DIAGNOSTIC_H_
