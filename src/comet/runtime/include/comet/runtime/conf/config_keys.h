// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RUNTIME_CONF_CONF_KEYS_H_
#define COMET_RUNTIME_CONF_CONF_KEYS_H_

#include "comet/core/essentials.h"
#include "comet/runtime/conf/config_value.h"

using namespace std::literals;

namespace comet {
namespace conf {
#define COMET_CONFIG_KEY(key, label) \
  inline constexpr ConfKey key{stringid::HashLiteral(label)};
#include "comet/runtime/conf/config_keys.inc"
#undef COMET_CONFIG_KEY

// Anti-aliasing.
static constexpr auto kRenderingAntiAliasingTypeNone{"none"sv};
static constexpr auto kRenderingAntiAliasingTypeMsaaX64{"msaax64"sv};
static constexpr auto kRenderingAntiAliasingTypeMsaaX32{"msaax32"sv};
static constexpr auto kRenderingAntiAliasingTypeMsaaX16{"msaax16"sv};
static constexpr auto kRenderingAntiAliasingTypeMsaaX8{"msaax8"sv};
static constexpr auto kRenderingAntiAliasingTypeMsaaX4{"msaax4"sv};
static constexpr auto kRenderingAntiAliasingTypeMsaaX2{"msaax2"sv};
static constexpr auto kRenderingAntiAliasingTypeMsaa{"msaa"sv};

// OpenGL.
static constexpr auto kRenderingDriverOpengl{"opengl"sv};

// Vulkan.
static constexpr auto kRenderingDriverVulkan{"vulkan"sv};

// Direct3D 12.
static constexpr auto kRenderingDriverDirect3d12{"direct3d12"sv};

// Other.
#ifdef COMET_DEBUG
static constexpr auto kRenderingDriverEmpty{"empty"sv};
#endif  // COMET_DEBUG
}  // namespace conf
}  // namespace comet

#endif  // COMET_RUNTIME_CONF_CONF_KEYS_H_
