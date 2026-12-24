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

namespace comet::resource {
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
  if (resource.type_id != resource.kResourceTypeId) return {};
  usize size{0};
  if (!serialization::GetSerializedSize(resource.value, size)) return {};
  return internal::PackPrismRecord(
      resource.id, resource.type_id, resource.kResourceTypeName, size,
      allocator, [&](serialization::BinaryWriter& writer) {
        return serialization::Serialize(writer, resource.value);
      });
}

template <PrismRecord T>
[[nodiscard]] bool TryUnpackPrismResource(
    const ResourceFile& file, memory::Allocator* allocator,
    PrismResource<T>& out) {
  constexpr auto name{PrismResource<T>::kResourceTypeName};
  if (!allocator ||
      file.resource_type_id != PrismResource<T>::kResourceTypeId ||
      file.compression_mode != CompressionMode::None ||
      !ValidateResourceFile(file)) {
    return false;
  }
  if (file.descr_size != name.size() ||
      memory::CompareMemory(file.descr.GetData(), name.data(), name.size()) !=
          0) {
    return false;
  }

  // Bound nested allocations separately from encoded bytes. Even an empty
  // record can be an element of a collection.
  constexpr usize kMaxStorage{128 * 1024 * 1024};
  constexpr usize kMaxElements{64 * 1024 * 1024};
  serialization::BinaryReader reader{
      file.data.GetData(), file.data_size, allocator, kMaxStorage,
      kMaxElements};
  PrismResource<T> decoded{};
  if (!internal::TryReadRecordIdentity(reader, file, decoded)) return false;
  if (!serialization::Deserialize(reader, decoded.value)) return false;
  if (reader.GetRemainingSize()) return false;
  out = std::move(decoded);
  return true;
}
}  // namespace comet::resource

#endif  // COMET_DATA_RESOURCE_PRISM_PRISM_RESOURCE_H_
