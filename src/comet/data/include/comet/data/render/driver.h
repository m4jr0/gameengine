// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RENDER_DRIVER_H_
#define COMET_DATA_RENDER_DRIVER_H_

#include "comet/core/debug/debug_label.h"
#include "comet/core/essentials.h"

namespace comet {
namespace render {
enum class DriverType : u8 { Unknown = 0, Empty, OpenGl, Vulkan, Direct3d12 };

inline const schar* GetDriverTypeLabel(DriverType type) {
  switch (type) {
    case DriverType::Unknown:
      return "unknown";
    case DriverType::Empty:
      return "empty";
    case DriverType::OpenGl:
      return "opengl";
    case DriverType::Vulkan:
      return "vulkan";
    case DriverType::Direct3d12:
      return "direct3d12";
    default:
      return kUnknownLabel;
  }
}
}  // namespace render
}  // namespace comet

#endif  // COMET_DATA_RENDER_DRIVER_H_
