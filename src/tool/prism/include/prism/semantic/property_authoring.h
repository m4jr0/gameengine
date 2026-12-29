// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_PROPERTY_AUTHORING_H_
#define PRISM_SEMANTIC_PROPERTY_AUTHORING_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/ascii.h"

namespace prism {
struct PropertyAuthoring {
  std::string alias{};
  bool is_required{false};

  // Keep each authored key a single, unambiguous diagnostic path segment.
  [[nodiscard]] static constexpr bool IsValidAlias(std::string_view key) {
    return ascii::IsIdentifier(key);
  }
};
}  // namespace prism

#endif  // PRISM_SEMANTIC_PROPERTY_AUTHORING_H_
