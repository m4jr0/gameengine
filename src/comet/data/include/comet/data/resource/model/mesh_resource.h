// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_MODEL_MESH_RESOURCE_H_
#define COMET_DATA_RESOURCE_MODEL_MESH_RESOURCE_H_

#include "comet/core/serialization/array_serialization.h"
#include "comet/core/serialization/math_serialization.h"
#include "comet/data/resource/common.h"
#include "comet/data/resource/model/mesh_data.h"

namespace comet {
namespace resource {
struct MeshResource : MeshData {
  RawResourceId resource_id{kInvalidRawResourceId};
};

struct StaticMeshResource : MeshResource {};
struct SkinnedMeshResource : MeshResource {};
}  // namespace resource

namespace serialization {
template <>
struct SerializationTraits<resource::StaticMeshResource>
    : SerializeAs<resource::MeshData> {};

template <>
struct SerializationTraits<resource::SkinnedMeshResource>
    : SerializeAs<resource::MeshData> {};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_MODEL_MESH_RESOURCE_H_
