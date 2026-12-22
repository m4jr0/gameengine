// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_MODEL_MODEL_NODE_NAME_H_
#define COMET_DATA_RESOURCE_MODEL_MODEL_NODE_NAME_H_

#include "comet/core/container/array.h"
#include "comet/core/serialization/serialization.h"

namespace comet {
namespace resource {
// Unterminated UTF-8 bytes with the original 32-bit wire length.
struct ModelNodeName : Array<schar> {
  using Array<schar>::operator=;
};
}  // namespace resource

namespace serialization {
template <>
struct SerializationTraits<resource::ModelNodeName> {
  template <typename A>
  static bool Write(A& archive, const resource::ModelNodeName& name) {
    return name.GetSize() <= kU32Max &&
           Serialize(archive, static_cast<u32>(name.GetSize())) &&
           archive.WriteBytes(name.GetData(), name.GetSize());
  }

  static bool Read(BinaryReader& reader, resource::ModelNodeName& name) {
    u32 count{};
    if (!Deserialize(reader, count) ||
        count > reader.GetRemainingSize() ||
        !reader.GetAllocator() ||
        !reader.ClaimCollection(count, sizeof(schar)))
      return false;
    Array<schar> bytes{reader.GetAllocator()};
    bytes.Resize(count);
    if (!reader.ReadBytes(bytes.GetData(), count)) return false;
    name = std::move(bytes);
    return true;
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_MODEL_MODEL_NODE_NAME_H_
