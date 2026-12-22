// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_MODEL_MESH_SUBASSET_ID_H_
#define COMET_DATA_RESOURCE_MODEL_MESH_SUBASSET_ID_H_

#include "comet/core/essentials.h"

namespace comet {
namespace resource {
inline constexpr u32 kInvalidMeshSubassetId{0};
inline constexpr u32 kReservedMeshSubassetId{kU32Max};

constexpr bool IsValidMeshSubassetId(u64 id) {
  return id != kInvalidMeshSubassetId && id < kReservedMeshSubassetId;
}
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_MODEL_MESH_SUBASSET_ID_H_
