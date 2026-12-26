// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_ASSET_PATH_H_
#define COMET_DATA_RESOURCE_ASSET_PATH_H_

#include "comet/core/essentials.h"

namespace comet {
namespace resource {
// Asset references always use project-relative paths and forward slashes.
// Check the original spelling before any filesystem normalization.
template <typename Char>
[[nodiscard]] constexpr bool IsCanonicalAssetPath(
    const Char* path, usize length) noexcept {
  if (!path || !length) return false;

  usize start{0};
  for (usize i{0}; i <= length; ++i) {
    if (i < length && path[i] != '/') {
      if (path[i] == '\\' || path[i] == ':' || path[i] == '\0') return false;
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
