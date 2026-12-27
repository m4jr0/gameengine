// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_ASSET_PATH_H_
#define COMET_DATA_RESOURCE_ASSET_PATH_H_

#include "comet/core/essentials.h"

namespace comet {
namespace resource {
template <typename Char>
[[nodiscard]] constexpr bool IsCanonicalAssetPath(
    const Char* path, usize length) noexcept {
  if (!path || !length) return false;

  // Asset references use the same spelling on every host.
  constexpr auto is_forbidden_character{
      [](Char ch) noexcept { return ch == '\\' || ch == ':' || ch == '\0'; }};

  usize start{0};
  for (usize i{0}; i <= length; ++i) {
    if (i < length && path[i] != '/') {
      if (is_forbidden_character(path[i])) return false;

      continue;
    }

    const auto size{i - start};
    if (!size) return false;

    if (path[start] == '.' &&
        (size == 1 || (size == 2 && path[start + 1] == '.'))) {
      return false;
    }

    start = i + 1;
  }

  return true;
}
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_ASSET_PATH_H_
