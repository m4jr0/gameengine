// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_RESOURCE_ARCHIVE_H_
#define COMET_DATA_RESOURCE_RESOURCE_ARCHIVE_H_

#include "comet/core/serialization/array_serialization.h"
#include "comet/core/serialization/math_serialization.h"
#include "comet/data/resource/resource_file.h"
#include "comet/data/resource/resource_id_serialization.h"

namespace comet {
namespace resource {
namespace internal {
// Prism describes the value. The envelope owns identity, compression and
// allocation policy. Only publish a complete, validated value.
template <typename A, typename R, typename T>
[[nodiscard]] bool WriteRecord(A& archive, const R& resource, const T& value) {
  return serialization::Serialize(archive, resource.id) &&
         serialization::Serialize(archive, resource.type_id) &&
         serialization::Serialize(archive, value);
}

template <typename R, typename T>
[[nodiscard]] usize RecordSize(const R& resource, const T& value) {
  serialization::SizeArchive size{};
  return WriteRecord(size, resource, value) ? size.GetOffset() : 0;
}

template <typename R>
[[nodiscard]] bool TryReadRecordIdentity(
    serialization::BinaryReader& reader, const ResourceFile& file, R& decoded) {
  if (!serialization::Deserialize(reader, decoded.id)) return false;
  if (!MatchesResourceId(file, decoded.id)) return false;
  if (!serialization::Deserialize(reader, decoded.type_id)) return false;
  return decoded.type_id == file.resource_type_id;
}
}  // namespace internal
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_RESOURCE_ARCHIVE_H_
