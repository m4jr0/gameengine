// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_COMET_RENDER_PERF_SHADING_H_
#define COMET_COMET_RENDER_PERF_SHADING_H_

#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "comet/core/essentials.h"

namespace comet {
namespace render {
namespace perf {

inline u32 GetWorldShadingFlags() {
  // Keep these bits in sync with both forward fragment shaders.
  static constexpr u32 kDirectionalOnly{0x10};
  static constexpr u32 kDiffuseOnly{0x20};
  static const u32 flags{[] {
#ifdef _MSC_VER
    char* value{nullptr};
    const auto error{_dupenv_s(&value, nullptr, "COMET_PERF_SHADING")};
    const std::string_view mode{error == 0 && value != nullptr ? value : ""};
#else
    const auto* value{std::getenv("COMET_PERF_SHADING")};
    const std::string_view mode{value != nullptr ? value : ""};
#endif  // _MSC_VER

    u32 result{0};
    if (mode == "sun") {
      result = kDirectionalOnly;
    } else if (mode == "simple") {
      result = kDirectionalOnly | kDiffuseOnly;
    }

    if (result != 0 || mode == "full") {
      std::fprintf(stderr, "[Comet perf] shading=%.*s\n",
                   static_cast<int>(mode.size()), mode.data());
    } else if (!mode.empty()) {
      std::fputs("[Comet perf] COMET_PERF_SHADING expects full, sun, or simple; "
                 "using full shading\n",
                 stderr);
    }

#ifdef _MSC_VER
    std::free(value);
#endif  // _MSC_VER
    return result;
  }()};

  return flags;
}

}  // namespace perf
}  // namespace render
}  // namespace comet

#endif  // COMET_COMET_RENDER_PERF_SHADING_H_
