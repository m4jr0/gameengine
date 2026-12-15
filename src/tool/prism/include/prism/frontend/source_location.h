// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_SOURCE_LOCATION_H_
#define PRISM_FRONTEND_SOURCE_LOCATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstddef>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
struct SourceLocation {
  std::size_t offset{0};
  std::size_t line{1};
  std::size_t column{1};
};

struct SourceSpan {
  SourceLocation start{};
  std::size_t length{0};
};
}  // namespace prism

#endif  // PRISM_FRONTEND_SOURCE_LOCATION_H_
