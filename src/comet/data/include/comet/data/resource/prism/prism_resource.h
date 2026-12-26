// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_PRISM_PRISM_RESOURCE_H_
#define COMET_DATA_RESOURCE_PRISM_PRISM_RESOURCE_H_

#include "comet/core/memory/memory_utils.h"
#include "comet/core/serialization/fixed_serialization.h"
#include "comet/core/serialization/string_serialization.h"
#include "comet/data/resource/resource.h"
#include "comet/data/resource/resource_archive.h"

namespace comet {
namespace resource {
inline constexpr schar kPrismResourcePrefix[]{"prism:"};

template <typename T>
concept PrismRecord = reflection::Reflected<T> &&
                      requires { reflection::ReflectionTraits<T>::kPrismName; };

namespace internal {
template <usize N>
consteval ResourceTypeId PrismTypeId(const schar (&name)[N]) {
  constexpr usize prefix{sizeof(kPrismResourcePrefix) - 1};
  schar tag[prefix + N]{};
  for (usize i{0}; i < prefix; ++i) tag[i] = kPrismResourcePrefix[i];
  for (usize i{0}; i < N; ++i) tag[prefix + i] = name[i];
  return stringid::HashLiteral(tag);
}

// assetc writes an already encoded value. Native callers serialize directly
// into the same uncompressed envelope without an intermediate buffer.
template <typename Write>
[[nodiscard]] ResourceFile PackPrismRecord(
    RawResourceId id, ResourceTypeId type, ResourceTypeName name, usize size,
    memory::Allocator* allocator, Write write) {
  constexpr usize header_size{sizeof(id) + sizeof(type)};
  if (!allocator ||
      id == kInvalidRawResourceId ||
      type == kInvalidResourceTypeId ||
      name.empty() ||
      size > kUSizeMax - header_size)
    return {};

  ResourceFile file{
      .resource_id = id,
      .resource_type_id = type,
      .compression_mode = CompressionMode::None,
      .descr_size = name.size(),
      .data_size = header_size + size,
      .packed_descr_size = name.size(),
      .packed_data_size = header_size + size,
      .descr = Array<u8>{allocator},
      .data = Array<u8>{allocator},
  };
  file.descr.Resize(name.size());
  memory::CopyMemory(file.descr.GetData(), name.data(), name.size());
  file.data.Resize(file.data_size);
  serialization::BinaryWriter writer{file.data.GetData(), file.data_size};
  if (!serialization::Serialize(writer, id)) return {};
  if (!serialization::Serialize(writer, type)) return {};
  if (!write(writer) || writer.GetOffset() != file.data_size) return {};
  return file;
}

template <typename R, PrismRecord T>
[[nodiscard]] ResourceFile PackPrismValue(
    const R& resource, const T& value, memory::Allocator* allocator,
    CompressionMode mode = CompressionMode::None) {
  if (resource.type_id != R::kResourceTypeId) return {};
  usize size{0};
  if (!serialization::GetSerializedSize(value, size)) return {};
  if (mode == CompressionMode::Lz4 &&
      size > kLz4MaxIntSize - sizeof(resource.id) - sizeof(resource.type_id))
    return {};
  auto file{PackPrismRecord(
      resource.id, resource.type_id,
      reflection::ReflectionTraits<T>::kPrismName, size, allocator,
      [&](serialization::BinaryWriter& writer) {
        return serialization::Serialize(writer, value);
      })};
  if (mode == CompressionMode::None || file.data.IsEmpty()) return file;

  ResourceFile packed{
      .resource_id = file.resource_id,
      .resource_type_id = file.resource_type_id,
      .compression_mode = mode,
      .descr = Array<u8>{allocator},
      .data = Array<u8>{allocator},
  };
  if (!TryPackResourceBlocks(
          packed, file.descr.GetData(), file.descr_size, file.data))
    return {};
  return packed;
}

template <PrismRecord T>
[[nodiscard]] bool MatchesPrismDescriptor(const ResourceFile& file) {
  constexpr ResourceTypeName name{reflection::ReflectionTraits<T>::kPrismName};
  if (file.descr_size != name.size()) return false;
  u8 decoded[name.size()]{};
  const auto* bytes{file.descr.GetData()};
  if (file.compression_mode == CompressionMode::Lz4) {
    if (!TryDecompressLz4(bytes, file.packed_descr_size, name.size(), decoded))
      return false;
    bytes = decoded;
  }
  return memory::CompareMemory(bytes, name.data(), name.size()) == 0;
}

struct PrismReadLimits {
  usize storage{128 * 1024 * 1024};
  usize elements{64 * 1024 * 1024};
  usize collection{kUSizeMax};
  usize byte_collection{collection};
};

// A compact record can own several native Array objects, each represented
// by just a count when empty. Bound their combined storage before allocating.
[[nodiscard]] inline PrismReadLimits RecordLimits(
    const ResourceFile& file, usize collection = kUSizeMax,
    usize storage_factor = 8) {
  const auto size{file.data_size};
  return {
      .storage = !storage_factor || size > kUSizeMax / storage_factor
                     ? 0
                     : size * storage_factor,
      .elements = size,
      .collection = collection};
}

// Decode into a private candidate. The owner validates before publication.
template <typename R, PrismRecord T>
[[nodiscard]] bool TryReadPrismValue(
    const ResourceFile& file, memory::Allocator* scratch,
    memory::Allocator* allocator, R& decoded, T& value,
    PrismReadLimits limits = {}) {
  if (!scratch || !allocator || file.resource_type_id != R::kResourceTypeId)
    return false;
  if (!ValidateResourceFile(file) || !MatchesPrismDescriptor<T>(file))
    return false;
  ResourcePayload data{scratch};
  if (!data.TryRead(file)) return false;
  serialization::BinaryReader reader{
      data.GetData(), data.GetSize(), allocator, limits.storage,
      limits.elements};
  reader.SetCollectionLimit(limits.collection, limits.byte_collection);
  if (!TryReadRecordIdentity(reader, file, decoded)) return false;
  if (!serialization::Deserialize(reader, value)) return false;
  return reader.GetRemainingSize() == 0;
}
}  // namespace internal

template <PrismRecord T>
struct PrismResourceTag {};

template <PrismRecord T>
struct PrismResource final : Resource {
  using Id = ResourceIdT<PrismResourceTag<T>>;
  static constexpr ResourceTypeName kResourceTypeName{
      reflection::ReflectionTraits<T>::kPrismName};
  static constexpr ResourceTypeId kResourceTypeId{
      internal::PrismTypeId(reflection::ReflectionTraits<T>::kPrismName)};

  PrismResource() { type_id = kResourceTypeId; }
  [[nodiscard]] Id GetId() const noexcept { return Id{id}; }

  T value{};
};

template <PrismRecord T>
[[nodiscard]] ResourceFile PackPrismResource(
    const PrismResource<T>& resource, memory::Allocator* allocator) {
  return internal::PackPrismValue(resource, resource.value, allocator);
}

template <PrismRecord T>
[[nodiscard]] bool TryUnpackPrismResource(
    const ResourceFile& file, memory::Allocator* allocator,
    PrismResource<T>& out) {
  if (file.compression_mode != CompressionMode::None) return false;
  PrismResource<T> decoded{};
  if (!internal::TryReadPrismValue(
          file, allocator, allocator, decoded, decoded.value))
    return false;
  out = std::move(decoded);
  return true;
}
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_PRISM_PRISM_RESOURCE_H_
