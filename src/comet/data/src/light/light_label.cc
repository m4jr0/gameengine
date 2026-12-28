// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/light/light_label.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/debug/debug_label.h"

namespace comet {
namespace light {
const schar* GetLightTypeLabel(LightType type) {
  if (type == LightType::Unknown) return "unknown";
  for (const auto& entry : kLightTypeNames) {
    if (entry.type == type) return entry.name;
  }
  return kUnknownLabel;
}

const schar* GetShadowTypeLabel(ShadowType type) {
  switch (type) {
    case ShadowType::None:
      return "none";
    case ShadowType::DirectionalOrtho:
      return "directional_ortho";
    case ShadowType::SpotPerspective:
      return "spot_perspective";
    case ShadowType::PointCubemap:
      return "point_cubemap";
    default:
      return kUnknownLabel;
  }
}
}  // namespace light
}  // namespace comet
