// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/resource_file.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <fstream>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/compression/compression.h"
#include "comet/core/file_system/file_system.h"
#include "comet/core/logger/logging.h"
#include "comet/core/math/math_scalar.h"
#include "comet/core/memory/memory_utils.h"
#include "comet/core/profiler/profiler.h"
#include "comet/core/string/c_string.h"
#include "comet/core/type_trait.h"

namespace comet {
namespace resource {
namespace {
bool ValidateBlock(CompressionMode mode, usize packed, usize size) {
  if (mode == CompressionMode::None) return packed == size;
  if (mode != CompressionMode::Lz4) return false;
  if (!packed && !size) return true;
  return AreValidLz4BlockSizes(packed, size);
}

bool ValidateHeader(const ResourceFile& file) {
  return file.resource_type_id != kInvalidResourceTypeId &&
         file.data_size != 0 &&
         ValidateBlock(file.compression_mode, file.packed_descr_size,
                       file.descr_size) &&
         ValidateBlock(file.compression_mode, file.packed_data_size,
                       file.data_size);
}

bool TryPackBlock(CompressionMode mode, const u8* src, usize size,
                  Array<u8>& out) {
  if (mode == CompressionMode::Lz4) return TryCompressLz4(src, size, out);
  if (mode != CompressionMode::None || !src || !size) return false;
  out.Resize(size);
  memory::CopyMemory(out.GetData(), src, size);
  return true;
}
}  // namespace

bool ValidateResourceFile(const ResourceFile& file) {
  return file.packed_descr_size == file.descr.GetSize() &&
         file.packed_data_size == file.data.GetSize() &&
         ValidateHeader(file);
}

bool TryPackResourceBlocks(ResourceFile& file, const u8* descr,
                           usize descr_size, const Array<u8>& data) {
  if (!TryPackBlock(file.compression_mode, descr, descr_size, file.descr) ||
      !TryPackBlock(file.compression_mode, data.GetData(), data.GetSize(),
                    file.data))
    return false;
  file.descr_size = descr_size;
  file.data_size = data.GetSize();
  file.packed_descr_size = file.descr.GetSize();
  file.packed_data_size = file.data.GetSize();
  return true;
}

bool ResourcePayload::TryRead(const ResourceFile& file) {
  if (!ValidateResourceFile(file) || file.data.IsEmpty()) return false;
  if (file.compression_mode == CompressionMode::Lz4) {
    if (!TryDecompressLz4(file.data, file.data_size, storage_)) return false;
    bytes_ = storage_.GetData();
  } else {
    bytes_ = file.data.GetData();
  }
  size_ = file.data_size;
  return true;
}

bool TryReadResourceIdentity(const ResourceFile& file,
                             const ResourcePayload& payload,
                             RawResourceId& id) {
  if (payload.GetSize() < sizeof(id) + sizeof(ResourceTypeId)) return false;
  ResourceTypeId type{};
  memory::CopyMemory(&id, payload.GetData(), sizeof(id));
  memory::CopyMemory(&type, payload.GetData() + sizeof(id), sizeof(type));
  return type == file.resource_type_id &&
         id != kInvalidRawResourceId &&
         (file.resource_id == kInvalidRawResourceId || file.resource_id == id);
}

bool SaveResourceFile(CTStringView path, const ResourceFile& file) {
  COMET_PROFILE("resource::SaveResourceFile");
  COMET_ASSERT(!path.IsEmpty(), "resource::SaveResourceFile", "path is empty");
  COMET_ASSERT(file.packed_descr_size == 0 || file.descr.GetData() != nullptr,
               "resource::SaveResourceFile",
               "descriptor payload is null for non-zero size",
               "packed_descr_size", file.packed_descr_size);
  COMET_ASSERT(file.packed_data_size == 0 || file.data.GetData() != nullptr,
               "resource::SaveResourceFile",
               "data payload is null for non-zero size", "packed_data_size",
               file.packed_data_size);

  if (!ValidateResourceFile(file)) return false;
  std::ofstream out_file;

  if (!OpenFileToWriteTo(path, out_file, false, true) || !out_file) {
    COMET_LOG_ERROR(LoggerType::Resource, "resource::SaveResourceFile",
                    "unable to open file for writing", "path", path);
    return false;
  }

  out_file.write(reinterpret_cast<const schar*>(&file.resource_type_id),
                 static_cast<std::streamsize>(sizeof(file.resource_type_id)));

  out_file.write(reinterpret_cast<const schar*>(&file.compression_mode),
                 static_cast<std::streamsize>(sizeof(file.compression_mode)));

  out_file.write(reinterpret_cast<const schar*>(&file.packed_descr_size),
                 static_cast<std::streamsize>(sizeof(file.packed_descr_size)));

  out_file.write(reinterpret_cast<const schar*>(&file.packed_data_size),
                 static_cast<std::streamsize>(sizeof(file.packed_data_size)));

  out_file.write(reinterpret_cast<const schar*>(&file.descr_size),
                 static_cast<std::streamsize>(sizeof(file.descr_size)));

  out_file.write(reinterpret_cast<const schar*>(&file.data_size),
                 static_cast<std::streamsize>(sizeof(file.data_size)));

  out_file.write(reinterpret_cast<const schar*>(file.descr.GetData()),
                 file.packed_descr_size);

  out_file.write(reinterpret_cast<const schar*>(file.data.GetData()),
                 file.packed_data_size);

  CloseFile(out_file);
  if (!out_file) {
    COMET_LOG_ERROR(LoggerType::Resource, "resource::SaveResourceFile",
                    "failed to write resource file", "path", path);
    return false;
  }
  return true;
}

bool ReadResourceFile(CTStringView path, ResourceFile& file) {
  std::ifstream in_file;
  if (!ReadResourceFileHeader(path, in_file, file)) {
    return false;
  }

  file.descr.Resize(file.packed_descr_size);
  file.data.Resize(file.packed_data_size);
  return ReadResourceFilePayload(path, in_file, file);
}

bool ReadResourceFileHeader(CTStringView path, std::ifstream& in_file,
                            ResourceFile& file) {
  COMET_ASSERT(!path.IsEmpty(), "resource::ReadResourceFileHeader",
               "path is empty");

  if (!OpenFileToReadFrom(path, in_file, true, true)) {
    COMET_LOG_ERROR(LoggerType::Resource, "resource::ReadResourceFileHeader",
                    "unable to open resource file", "path", path);
    return false;
  }

  const auto file_end{in_file.tellg()};
  in_file.seekg(0);

  in_file.read(reinterpret_cast<schar*>(&file.resource_type_id),
               sizeof(ResourceTypeId));
  in_file.read(reinterpret_cast<schar*>(&file.compression_mode),
               sizeof(file.compression_mode));
  in_file.read(reinterpret_cast<schar*>(&file.packed_descr_size),
               sizeof(file.packed_descr_size));
  in_file.read(reinterpret_cast<schar*>(&file.packed_data_size),
               sizeof(file.packed_data_size));
  in_file.read(reinterpret_cast<schar*>(&file.descr_size),
               sizeof(file.descr_size));
  in_file.read(reinterpret_cast<schar*>(&file.data_size),
               sizeof(file.data_size));

  const auto payload_start{in_file.tellg()};
  if (!in_file.good() ||
      payload_start < std::streampos{0} ||
      payload_start > file_end) {
    COMET_LOG_ERROR(LoggerType::Resource, "resource::ReadResourceFileHeader",
                    "failed to read resource file header", "path", path);
    CloseFile(in_file);
    return false;
  }

  const auto payload_size{static_cast<usize>(file_end - payload_start)};

  if (!ValidateHeader(file) ||
      file.packed_descr_size > payload_size ||
      file.packed_data_size > payload_size - file.packed_descr_size) {
    COMET_LOG_ERROR(LoggerType::Resource, "resource::ReadResourceFileHeader",
                    "invalid resource header or truncated payload", "path",
                    path);
    CloseFile(in_file);
    return false;
  }

  return true;
}

bool ReadResourceFilePayload(CTStringView path, std::ifstream& in_file,
                             ResourceFile& file) {
  if (file.descr.GetSize() != file.packed_descr_size ||
      file.data.GetSize() != file.packed_data_size) {
    COMET_LOG_ERROR(LoggerType::Resource, "resource::ReadResourceFilePayload",
                    "resource payload buffers are not sized", "path", path);
    CloseFile(in_file);
    return false;
  }

  in_file.read(reinterpret_cast<schar*>(file.descr.GetData()),
               file.packed_descr_size);
  in_file.read(reinterpret_cast<schar*>(file.data.GetData()),
               file.packed_data_size);

  if (!in_file.good()) {
    COMET_LOG_ERROR(LoggerType::Resource, "resource::ReadResourceFilePayload",
                    "failed to read resource file payload", "path", path);
    CloseFile(in_file);
    return false;
  }

  CloseFile(in_file);
  return true;
}
}  // namespace resource
}  // namespace comet
