// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_PRISM_PRISM_RESOURCE_H_
#define COMET_DATA_RESOURCE_PRISM_PRISM_RESOURCE_H_

// External. ///////////////////////////////////////////////////////////////////
#include "prism/validation.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/memory_utils.h"
#include "comet/core/serialization/fixed_serialization.h"
#include "comet/core/serialization/string_serialization.h"
#include "comet/data/resource/resource.h"
#include "comet/data/resource/resource_archive.h"

namespace comet {
namespace resource {
inline constexpr schar kPrismResourcePrefix[]{"prism:"};

// A record is a reflected C++ type possessing a Prism name.
template <typename T>
concept PrismRecord = reflection::Reflected<T> &&
                      requires { reflection::ReflectionTraits<T>::kPrismName; };

// Reader budgets limit cumulative decoded allocations and element counts.
// Collection limits apply to each individual array.
inline constexpr usize kDefaultPrismStorageBudget{128 * 1024 * 1024};
inline constexpr usize kDefaultPrismElementBudget{64 * 1024 * 1024};
inline constexpr usize kDefaultPrismStorageFactor{8};

struct PrismReadLimits {
  usize storage{kDefaultPrismStorageBudget};
  usize elements{kDefaultPrismElementBudget};
  usize collection{kUSizeMax};
  usize byte_collection{collection};
};

// In-memory arrays can be larger than their wire counts. Reject allocation
// on overflow rather than allowing a wrapped or unlimited budget.
[[nodiscard]] constexpr usize GetPrismStorageBudget(
    usize size, usize factor = kDefaultPrismStorageFactor) noexcept {
  if (!factor || size > kUSizeMax / factor) return 0;
  return size * factor;
}

[[nodiscard]] inline PrismReadLimits GetPrismRecordLimits(
    const ResourceFile& file, usize collection = kUSizeMax,
    usize storage_factor = kDefaultPrismStorageFactor) {
  return {
      .storage = GetPrismStorageBudget(file.data_size, storage_factor),
      .elements = file.data_size,
      .collection = collection,
  };
}

namespace internal {
template <usize N>
consteval ResourceTypeId PrismTypeId(const schar (&name)[N]) {
  constexpr usize prefix{sizeof(kPrismResourcePrefix) - 1};
  schar tag[prefix + N]{};

  for (usize i{0}; i < prefix; ++i) tag[i] = kPrismResourcePrefix[i];
  for (usize i{0}; i < N; ++i) tag[prefix + i] = name[i];

  return stringid::HashLiteral(tag);
}

template <typename Write>
[[nodiscard]] ResourceFile PackPrismRecord(
    RawResourceId id, ResourceTypeId type, ResourceTypeName name, usize size,
    memory::Allocator* allocator, Write write) {
  constexpr usize header_size{sizeof(id) + sizeof(type)};

  if (!allocator ||
      id == kInvalidRawResourceId ||
      type == kInvalidResourceTypeId ||
      name.empty() ||
      size > kUSizeMax - header_size) {
    return {};
  }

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

template <PrismRecord T>
[[nodiscard]] bool ValidateRecord(
    const T& value, prism::ValidationDiagnostic* diagnostic) {
  if constexpr (requires { ValidatePrism(value, nullptr, diagnostic); }) {
    return ValidatePrism(value, nullptr, diagnostic);
  } else if constexpr (requires { ValidatePrism(value); }) {
    return ValidatePrism(value);
  }
  return true;
}

// Used after a domain validator has already checked the complete record.
// Keep this separate so scene tables only need one validation pass.
template <typename R, PrismRecord T>
[[nodiscard]] ResourceFile PackValidatedPrismValue(
    const R& resource, const T& value, CompressionMode mode,
    memory::Allocator* allocator) {
  if (resource.type_id != R::kResourceTypeId) return {};

  usize size{0};
  if (!serialization::GetSerializedSize(value, size)) return {};

  if (mode == CompressionMode::Lz4 &&
      size > kLz4MaxIntSize - sizeof(resource.id) - sizeof(resource.type_id)) {
    return {};
  }

  auto file{internal::PackPrismRecord(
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
          packed, file.descr.GetData(), file.descr_size, file.data)) {
    return {};
  }

  return packed;
}

}  // namespace internal

// Validate the record before encoding it. Resource-specific relationships
// (e.g. mesh indices) are checked by the corresponding resource packer.
template <typename R, PrismRecord T>
[[nodiscard]] ResourceFile PackPrismValue(
    const R& resource, const T& value, CompressionMode mode,
    memory::Allocator* allocator,
    prism::ValidationDiagnostic* diagnostic = nullptr) {
  if (diagnostic) diagnostic->Clear();
  if (!internal::ValidateRecord(value, diagnostic)) return {};
  return internal::PackValidatedPrismValue(resource, value, mode, allocator);
}

template <typename R, PrismRecord T>
[[nodiscard]] ResourceFile PackPrismValue(
    const R& resource, const T& value, memory::Allocator* allocator) {
  return PackPrismValue(resource, value, CompressionMode::None, allocator);
}

namespace internal {
template <PrismRecord T>
[[nodiscard]] bool MatchesPrismDescriptor(const ResourceFile& file) {
  constexpr ResourceTypeName name{reflection::ReflectionTraits<T>::kPrismName};
  if (file.descr_size != name.size()) return false;

  u8 decoded[name.size()]{};
  const auto* bytes{file.descr.GetData()};

  if (file.compression_mode == CompressionMode::Lz4) {
    if (!TryDecompressLz4(
            bytes, file.packed_descr_size, name.size(), decoded)) {
      return false;
    }

    bytes = decoded;
  }

  return memory::CompareMemory(bytes, name.data(), name.size()) == 0;
}

// Only decode here. Callers must validate the staged record, including
// domain-specific relationships, before publishing it.
template <typename R, PrismRecord T>
[[nodiscard]] bool TryReadPrismValue(
    const ResourceFile& file, memory::Allocator* scratch,
    memory::Allocator* allocator, R& decoded, T& value,
    PrismReadLimits limits = {}) {
  if (!scratch || !allocator || file.resource_type_id != R::kResourceTypeId) {
    return false;
  }

  if (!ValidateResourceFile(file) || !MatchesPrismDescriptor<T>(file)) {
    return false;
  }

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

// Decode into a temporary so an invalid record cannot partially replace out.
template <typename R, PrismRecord T>
[[nodiscard]] bool TryUnpackPrismValue(
    const ResourceFile& file, memory::Allocator* scratch,
    memory::Allocator* allocator, T R::* member, R& out,
    PrismReadLimits limits = {},
    prism::ValidationDiagnostic* diagnostic = nullptr) {
  if (diagnostic) diagnostic->Clear();
  if (!member) return false;

  R decoded{};
  if (!internal::TryReadPrismValue(
          file, scratch, allocator, decoded, decoded.*member, limits)) {
    return false;
  }

  if (!internal::ValidateRecord(decoded.*member, diagnostic)) return false;
  out = std::move(decoded);
  return true;
}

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
    const PrismResource<T>& resource, CompressionMode mode,
    memory::Allocator* allocator,
    prism::ValidationDiagnostic* diagnostic = nullptr) {
  return PackPrismValue(resource, resource.value, mode, allocator, diagnostic);
}

template <PrismRecord T>
[[nodiscard]] ResourceFile PackPrismResource(
    const PrismResource<T>& resource, memory::Allocator* allocator,
    prism::ValidationDiagnostic* diagnostic = nullptr) {
  return PackPrismResource(
      resource, CompressionMode::None, allocator, diagnostic);
}

template <PrismRecord T>
[[nodiscard]] bool TryUnpackPrismResource(
    const ResourceFile& file, memory::Allocator* scratch,
    memory::Allocator* allocator, PrismResource<T>& out,
    PrismReadLimits limits = {},
    prism::ValidationDiagnostic* diagnostic = nullptr) {
  return TryUnpackPrismValue(
      file, scratch, allocator, &PrismResource<T>::value, out, limits,
      diagnostic);
}

template <PrismRecord T>
[[nodiscard]] bool TryUnpackPrismResource(
    const ResourceFile& file, memory::Allocator* allocator,
    PrismResource<T>& out, PrismReadLimits limits = {},
    prism::ValidationDiagnostic* diagnostic = nullptr) {
  return TryUnpackPrismResource(
      file, allocator, allocator, out, limits, diagnostic);
}
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_PRISM_PRISM_RESOURCE_H_
