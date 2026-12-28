// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_METADATA_H_
#define PRISM_SEMANTIC_METADATA_H_

// External. ///////////////////////////////////////////////////////////////////
#include <map>
#include <string>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/property_authoring.h"

namespace prism {
// Keys are dotted identifiers. Consumers own their meaning. A marker has
// an empty value, so a missing key can be distinguished from a present flag.
struct Metadata {
  std::map<std::string, std::string, std::less<>> entries{};

  [[nodiscard]] static constexpr bool IsValidKey(std::string_view key) {
    for (;;) {
      const auto dot{key.find('.')};
      if (!PropertyAuthoring::IsValidAlias(key.substr(0, dot))) return false;
      if (dot == std::string_view::npos) return true;
      key.remove_prefix(dot + 1);
    }
  }

  [[nodiscard]] const char* Find(std::string_view key) const {
    const auto it{entries.find(key)};
    return it == entries.end() ? nullptr : it->second.c_str();
  }
};

using RecordMetadata = Metadata;
}  // namespace prism

#endif  // PRISM_SEMANTIC_METADATA_H_
