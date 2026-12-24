// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_MODEL_MESH_RESOURCE_H_
#define COMET_DATA_RESOURCE_MODEL_MESH_RESOURCE_H_

#include "comet/core/serialization/array_serialization.h"
#include "comet/core/serialization/math_serialization.h"
#include "comet/data/resource/common.h"
#include "comet/data/resource/model/mesh_data.h"

namespace comet::resource {
// The owning model supplies resource_id after decoding.
struct MeshResource : MeshData {
  RawResourceId resource_id{kInvalidRawResourceId};
};

struct StaticMeshResource : MeshResource {};
struct SkinnedMeshResource : MeshResource {};
}  // namespace comet::resource

namespace comet::serialization {
template <typename T>
  requires(
      is_same_v<T, resource::StaticMeshResource> ||
      is_same_v<T, resource::SkinnedMeshResource>)
struct SerializationTraits<T> {
  template <typename A>
  static bool Write(A& archive, const T& mesh) {
    return Serialize(archive, static_cast<const resource::MeshData&>(mesh));
  }

  static bool Read(BinaryReader& reader, T& mesh) {
    return Deserialize(reader, static_cast<resource::MeshData&>(mesh));
  }
};
}  // namespace comet::serialization

#endif  // COMET_DATA_RESOURCE_MODEL_MESH_RESOURCE_H_
