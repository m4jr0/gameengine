// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_RESOURCE_ID_SERIALIZATION_H_
#define COMET_DATA_RESOURCE_RESOURCE_ID_SERIALIZATION_H_

#include "comet/core/serialization/serialization.h"
#include "comet/data/resource/resource_id.h"

namespace comet {
namespace serialization {
template <typename Tag>
struct SerializationTraits<resource::ResourceIdT<Tag>> {
  template <typename A>
  static bool Write(A& archive, const resource::ResourceIdT<Tag>& value) {
    return Serialize(archive, value.GetValue());
  }

  static bool Read(BinaryReader& archive, resource::ResourceIdT<Tag>& value) {
    resource::RawResourceId decoded{};
    if (!Deserialize(archive, decoded)) return false;
    value = resource::ResourceIdT<Tag>{decoded};
    return true;
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_RESOURCE_ID_SERIALIZATION_H_
