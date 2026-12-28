// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_PROPERTY_AUTHORING_H_
#define PRISM_SEMANTIC_PROPERTY_AUTHORING_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
// Presence is an input rule. A constructed value has no missing fields.
struct PropertyAuthoring {
  std::string alias{};
  bool is_required{false};

  // Keep each authored key a single, unambiguous diagnostic path segment.
  [[nodiscard]] static constexpr bool IsValidAlias(std::string_view key) {
    constexpr std::string_view kCharacters{
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789"};
    return !key.empty() &&
           !(key.front() >= '0' && key.front() <= '9') &&
           key.find_first_not_of(kCharacters) == std::string_view::npos;
  }
};
}  // namespace prism

#endif  // PRISM_SEMANTIC_PROPERTY_AUTHORING_H_
