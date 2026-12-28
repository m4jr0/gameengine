// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_LIGHT_LIGHT_LABEL_H_
#define COMET_DATA_LIGHT_LIGHT_LABEL_H_

#include "comet/core/essentials.h"
#include "comet/data/light/light.h"

namespace comet {
namespace light {
// These names are part of the authored asset format. Display labels may
// reuse them, but changing a label must not change accepted input.
struct LightTypeName {
  LightType type{LightType::Unknown};
  const schar* name{nullptr};
};

inline constexpr LightTypeName kLightTypeNames[]{
    {LightType::Directional, "directional"},
    {LightType::Spot, "spot"},
    {LightType::Point, "point"},
};

const schar* GetLightTypeLabel(LightType type);
const schar* GetShadowTypeLabel(ShadowType type);
}  // namespace light
}  // namespace comet

#endif  // COMET_DATA_LIGHT_LIGHT_LABEL_H_
