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

template <typename R, typename T>
[[nodiscard]] ResourceFile PackRecord(
    const R& resource, const T& value, CompressionMode mode,
    memory::Allocator* allocator) {
  if (!allocator ||
      resource.type_id != R::kResourceTypeId ||
      !resource.GetId()) {
    return {};
  }

  const auto size{RecordSize(resource, value)};
  if (!size) return {};

  Array<u8> data{allocator};
  data.Resize(size);
  serialization::BinaryWriter writer{data.GetData(), size};
  if (!WriteRecord(writer, resource, value)) return {};

  ResourceFile file{
      .resource_id = resource.id,
      .resource_type_id = resource.type_id,
      .compression_mode = mode,
      .descr = Array<u8>{allocator},
      .data = Array<u8>{allocator},
  };

  if (!TryPackResourceBlocks(file, resource.descr, data)) {
    return {};
  }

  return file;
}

// A nested array can require a full Array object for a single encoded u64
// count. Limit aggregate collection storage relative to the record size.
[[nodiscard]] inline bool TryGetRecordAllocationBudget(
    usize size, usize& budget) {
  constexpr usize kMaxStorageFactor{8};
  if (size > kUSizeMax / kMaxStorageFactor) return false;
  budget = size * kMaxStorageFactor;
  return true;
}

template <typename R>
[[nodiscard]] bool TryReadRecordIdentity(
    serialization::BinaryReader& reader, const ResourceFile& file, R& decoded) {
  if (!serialization::Deserialize(reader, decoded.id)) return false;
  if (!MatchesResourceId(file, decoded.id)) return false;
  if (!serialization::Deserialize(reader, decoded.type_id)) return false;
  return decoded.type_id == file.resource_type_id;
}

template <typename R, typename T, typename Validate>
[[nodiscard]] bool TryUnpackRecord(
    const ResourceFile& file, memory::Allocator* scratch,
    memory::Allocator* allocator, R* out, T R::* member, Validate validate) {
  if (!out ||
      !scratch ||
      !allocator ||
      file.resource_type_id != R::kResourceTypeId) {
    return false;
  }

  R decoded{};
  if (!TryReadResourceDescriptor(file, decoded.descr) ||
      decoded.descr.version != decoded.descr.kVersion) {
    return false;
  }

  ResourcePayload data{scratch};
  if (!data.TryRead(file)) return false;

  usize budget{0};
  if (!TryGetRecordAllocationBudget(data.GetSize(), budget)) return false;

  serialization::BinaryReader reader{
      data.GetData(), data.GetSize(), allocator, budget, data.GetSize()};
  if (!TryReadRecordIdentity(reader, file, decoded)) return false;
  if (!serialization::Deserialize(reader, decoded.*member)) return false;
  if (reader.GetRemainingSize()) return false;
  if (!validate(decoded)) return false;

  *out = std::move(decoded);
  return true;
}
}  // namespace internal
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_RESOURCE_ARCHIVE_H_
