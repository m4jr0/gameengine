#ifndef PRISM_FRONTEND_SOURCE_LOCATION_H_
#define PRISM_FRONTEND_SOURCE_LOCATION_H_

#include "prism/core/string.h"

namespace prism {
struct SourceLocation {
  Size offset{0};
  Size line{1};
  Size column{1};
};

struct SourceSpan {
  SourceLocation start{};
  Size length{0};
};
}  // namespace prism

#endif  // PRISM_FRONTEND_SOURCE_LOCATION_H_
