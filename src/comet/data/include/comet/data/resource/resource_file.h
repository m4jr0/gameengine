// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_RESOURCE_FILE_H_
#define COMET_DATA_RESOURCE_RESOURCE_FILE_H_

#include <iosfwd>
#include <type_traits>

#include "comet/core/compression/compression.h"
#include "comet/core/container/array.h"
#include "comet/core/essentials.h"
#include "comet/core/memory/memory.h"
#include "comet/core/string/tstring.h"
#include "comet/core/type_trait.h"
#include "comet/data/resource/common.h"
#include "comet/data/resource/label/common_label.h"
#include "comet/data/resource/resource_id.h"

namespace comet {
namespace resource {
struct ResourceFile {
  RawResourceId resource_id{kInvalidRawResourceId};
  ResourceTypeId resource_type_id{kInvalidResourceTypeId};
  CompressionMode compression_mode{CompressionMode::None};
  usize descr_size{0};
  usize data_size{0};
  usize packed_descr_size{0};
  usize packed_data_size{0};
  Array<u8> descr{};
  Array<u8> data{};
};

// Shared envelope checks precede any allocation based on external sizes.
[[nodiscard]] bool ValidateResourceFile(const ResourceFile& file);
[[nodiscard]] bool TryPackResourceBlocks(ResourceFile& file, const u8* descr,
                                         usize descr_size,
                                         const Array<u8>& data);

template <typename T>
[[nodiscard]] bool TryPackResourceBlocks(ResourceFile& file, const T& descr,
                                         const Array<u8>& data) {
  static_assert(std::is_trivially_copyable_v<T>);
  return TryPackResourceBlocks(file, reinterpret_cast<const u8*>(&descr),
                               sizeof(T), data);
}

template <typename T>
[[nodiscard]] bool TryReadResourceDescriptor(const ResourceFile& file, T& out) {
  static_assert(std::is_trivially_copyable_v<T>);
  if (!ValidateResourceFile(file) || file.descr_size != sizeof(T)) return false;
  if (file.compression_mode == CompressionMode::None) {
    memory::CopyMemory(&out, file.descr.GetData(), sizeof(T));
    return true;
  }
  T decoded{};
  if (!TryDecompressLz4(file.descr.GetData(), file.packed_descr_size, sizeof(T),
                        reinterpret_cast<u8*>(&decoded)))
    return false;
  out = decoded;
  return true;
}

// Uncompressed data borrows file storage. Compressed data lives in scratch.
// In either case the returned view is valid only for this decode operation.
class ResourcePayload {
 public:
  explicit ResourcePayload(memory::Allocator* scratch) : storage_{scratch} {}
  ResourcePayload(const ResourcePayload&) = delete;
  ResourcePayload& operator=(const ResourcePayload&) = delete;
  [[nodiscard]] bool TryRead(const ResourceFile& file);
  const u8* GetData() const { return bytes_; }
  usize GetSize() const { return size_; }

 private:
  Array<u8> storage_;
  const u8* bytes_{nullptr};
  usize size_{0};
};

[[nodiscard]] bool TryReadResourceIdentity(const ResourceFile& file,
                                           const ResourcePayload& payload,
                                           RawResourceId& id);

[[nodiscard]] bool SaveResourceFile(CTStringView path,
                                    const ResourceFile& file);
[[nodiscard]] bool ReadResourceFile(CTStringView path, ResourceFile& file);

// On success the stream remains open, positioned at the payload. Resize the
// two buffers before reading it; this lets callers choose where allocation
// runs.
[[nodiscard]] bool ReadResourceFileHeader(CTStringView path,
                                          std::ifstream& in_file,
                                          ResourceFile& file);
[[nodiscard]] bool ReadResourceFilePayload(CTStringView path,
                                           std::ifstream& in_file,
                                           ResourceFile& file);
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_RESOURCE_FILE_H_
