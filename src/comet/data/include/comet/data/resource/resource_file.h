// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_RESOURCE_FILE_H_
#define COMET_DATA_RESOURCE_RESOURCE_FILE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <iosfwd>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/compression/compression.h"
#include "comet/core/container/array.h"
#include "comet/core/essentials.h"
#include "comet/core/memory/memory.h"
#include "comet/core/string/tstring.h"
#include "comet/core/type_trait.h"
#include "comet/data/resource/common.h"
#include "comet/data/resource/resource_id.h"

namespace comet {
namespace resource {
// Shared by all cooked resources.
// Only the file layout is versioned here.
// The signature has exactly four bytes, with no trailing null.
inline constexpr u8 kResourceFileMagic[]{'C', 'M', 'T', 'R'};
inline constexpr u16 kResourceFileVersion{1};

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

// A file read from disk may have no externally supplied ID to match.
[[nodiscard]] inline bool MatchesResourceId(
    const ResourceFile& file, RawResourceId id) {
  if (id == kInvalidRawResourceId) return false;
  return file.resource_id == kInvalidRawResourceId || file.resource_id == id;
}

[[nodiscard]] bool ValidateResourceFile(const ResourceFile& file);
[[nodiscard]] bool TryPackResourceBlocks(
    ResourceFile& file, const u8* descr, usize descr_size,
    const Array<u8>& data);

// Give the binary reader a contiguous view of the uncompressed bytes.
// The view borrows file storage or, for compressed data, scratch storage owned
// by this payload. It is valid only for the current decode operation.
class ResourcePayload {
 public:
  explicit ResourcePayload(memory::Allocator* scratch) : storage_{scratch} {}
  ResourcePayload(const ResourcePayload&) = delete;

  ResourcePayload& operator=(const ResourcePayload&) = delete;

  [[nodiscard]] bool TryRead(const ResourceFile& file);

  [[nodiscard]] const u8* GetData() const { return bytes_; }
  [[nodiscard]] usize GetSize() const { return size_; }

 private:
  Array<u8> storage_{};
  const u8* bytes_{nullptr};
  usize size_{0};
};

[[nodiscard]] bool SaveResourceFile(
    CTStringView path, const ResourceFile& file);
[[nodiscard]] bool ReadResourceFile(CTStringView path, ResourceFile& file);

// On success the stream remains open at the payload.
// Resize descr and data to their packed sizes before reading.
// The runtime does this on the calling fiber, because its allocators cannot run
// on the I/O worker that fills the buffers.
[[nodiscard]] bool ReadResourceFileHeader(
    CTStringView path, std::ifstream& in_file, ResourceFile& file);
[[nodiscard]] bool ReadResourceFilePayload(
    CTStringView path, std::ifstream& in_file, ResourceFile& file);
}  // namespace resource
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_RESOURCE_FILE_H_
