// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_GENERATOR_CPP_CPP_BINDING_UTILS_H_
#define PRISM_GENERATOR_CPP_CPP_BINDING_UTILS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <initializer_list>
#include <string_view>

#include "toml++/toml.hpp"
////////////////////////////////////////////////////////////////////////////////

namespace prism {
namespace cpp_detail {
inline bool ValidateKeys(const toml::table& table,
                         std::initializer_list<std::string_view> keys) {
  for (const auto& [key, node] : table) {
    if (std::find(keys.begin(), keys.end(), key.str()) == keys.end()) {
      return false;
    }
  }

  return true;
}

inline bool IsText(std::string_view value) {
  // Include the null character in the set of forbidden characters.
  return !value.empty() &&
         value.find_first_of("\r\n\0", 0, 3) == std::string_view::npos;
}

inline bool IsHeader(std::string_view value) {
  return IsText(value) && value.find_first_of("\"<>") == std::string_view::npos;
}
}  // namespace cpp_detail
}  // namespace prism

#endif  // PRISM_GENERATOR_CPP_CPP_BINDING_UTILS_H_
