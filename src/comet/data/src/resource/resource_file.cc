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
#include "comet/core/memory/memory_utils.h"
#include "comet/core/profiler/profiler.h"
#include "comet/core/serialization/serialization.h"
#include "comet/core/string/c_string.h"

namespace comet {
namespace resource {
namespace {
// Serialize each field in little-endian order without padding.
static_assert(is_same_v<ResourceTypeId, u32>);
static_assert(is_same_v<underlying_type_t<CompressionMode>, u8>);
constexpr usize kHeaderSize{
    sizeof(kResourceFileMagic) +    // Signature.
    sizeof(kResourceFileVersion) +  // Version.
    sizeof(u32) +                   // Type.
    sizeof(u8) +                    // Compression mode.

    /*
     * Four byte counts:
     *   * packed_descr_size: descriptor size on disk.
     *   * packed_data_size: data size on disk.
     *   * descr_size: descriptor size after decompression.
     *   * data_size: data size after decompression.
     */
    4 * sizeof(u64)};

bool EncodeHeader(const ResourceFile& file, u8 (&bytes)[kHeaderSize]) {
  serialization::BinaryWriter writer{bytes, sizeof(bytes)};
  using serialization::Serialize;

  return writer.WriteBytes(kResourceFileMagic, sizeof(kResourceFileMagic)) &&
         Serialize(writer, kResourceFileVersion) &&
         Serialize(writer, file.resource_type_id) &&
         Serialize(writer, file.compression_mode) &&
         Serialize(writer, u64{file.packed_descr_size}) &&
         Serialize(writer, u64{file.packed_data_size}) &&
         Serialize(writer, u64{file.descr_size}) &&
         Serialize(writer, u64{file.data_size}) &&
         writer.GetOffset() == sizeof(bytes);
}

bool ReadSize(serialization::BinaryReader& reader, usize& size) {
  u64 encoded{0};
  if (!serialization::Deserialize(reader, encoded) || encoded > kUSizeMax) {
    return false;
  }

  size = static_cast<usize>(encoded);
  return true;
}

bool ReadHeader(std::ifstream& stream, CTStringView path, ResourceFile& file) {
  u8 bytes[kHeaderSize]{};
  if (!stream.read(reinterpret_cast<schar*>(bytes), sizeof(bytes))) {
    COMET_LOG_ERROR(
        LoggerType::Resource, "resource::ReadResourceFileHeader",
        "failed to read resource file header", "path", path);
    return false;
  }

  serialization::BinaryReader reader{bytes, sizeof(bytes)};
  u8 magic[sizeof(kResourceFileMagic)]{};
  if (!reader.ReadBytes(magic, sizeof(magic)) ||
      memory::CompareMemory(magic, kResourceFileMagic, sizeof(magic)) != 0) {
    COMET_LOG_ERROR(
        LoggerType::Resource, "resource::ReadResourceFileHeader",
        "invalid resource file signature", "path", path);
    return false;
  }

  u16 version{0};
  if (!serialization::Deserialize(reader, version) ||
      version != kResourceFileVersion) {
    COMET_LOG_ERROR(
        LoggerType::Resource, "resource::ReadResourceFileHeader",
        "unsupported resource file version", "path", path, "version", version,
        "expected", kResourceFileVersion);
    return false;
  }

  return serialization::Deserialize(reader, file.resource_type_id) &&
         serialization::Deserialize(reader, file.compression_mode) &&
         ReadSize(reader, file.packed_descr_size) &&
         ReadSize(reader, file.packed_data_size) &&
         ReadSize(reader, file.descr_size) &&
         ReadSize(reader, file.data_size) &&
         reader.GetRemainingSize() == 0;
}

bool ValidateBlock(CompressionMode mode, usize packed, usize size) {
  if (mode == CompressionMode::None) return packed == size;
  if (mode != CompressionMode::Lz4) return false;
  if (!packed && !size) return true;

  return AreValidLz4BlockSizes(packed, size);
}

bool ValidateHeader(const ResourceFile& file) {
  if (file.resource_type_id == kInvalidResourceTypeId) return false;
  if (!file.data_size) return false;

  if (!ValidateBlock(
          file.compression_mode, file.packed_descr_size, file.descr_size)) {
    return false;
  }

  return ValidateBlock(
      file.compression_mode, file.packed_data_size, file.data_size);
}

bool TryPackBlock(
    CompressionMode mode, const u8* src, usize size, Array<u8>& out) {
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

bool TryPackResourceBlocks(
    ResourceFile& file, const u8* descr, usize descr_size,
    const Array<u8>& data) {
  if (!TryPackBlock(file.compression_mode, descr, descr_size, file.descr)) {
    return false;
  }

  if (!TryPackBlock(
          file.compression_mode, data.GetData(), data.GetSize(), file.data)) {
    return false;
  }

  file.descr_size = descr_size;
  file.data_size = data.GetSize();
  file.packed_descr_size = file.descr.GetSize();
  file.packed_data_size = file.data.GetSize();
  return true;
}

bool ResourcePayload::TryRead(const ResourceFile& file) {
  if (!ValidateResourceFile(file) || file.data.IsEmpty()) return false;

  if (file.compression_mode == CompressionMode::Lz4) {
    if (!TryDecompressLz4(file.data, file.data_size, storage_)) {
      return false;
    }

    bytes_ = storage_.GetData();
  } else {
    bytes_ = file.data.GetData();
  }

  size_ = file.data_size;
  return true;
}

bool SaveResourceFile(CTStringView path, const ResourceFile& file) {
  COMET_PROFILE("resource::SaveResourceFile");
  COMET_ASSERT(!path.IsEmpty(), "resource::SaveResourceFile", "path is empty");
  COMET_ASSERT(
      file.packed_descr_size == 0 || file.descr.GetData() != nullptr,
      "resource::SaveResourceFile",
      "descriptor payload is null for non-zero size", "packed_descr_size",
      file.packed_descr_size);
  COMET_ASSERT(
      file.packed_data_size == 0 || file.data.GetData() != nullptr,
      "resource::SaveResourceFile", "data payload is null for non-zero size",
      "packed_data_size", file.packed_data_size);

  u8 header[kHeaderSize]{};
  if (!ValidateResourceFile(file) || !EncodeHeader(file, header)) {
    return false;
  }

  std::ofstream out_file;

  if (!OpenFileToWriteTo(path, out_file, false, true) || !out_file) {
    COMET_LOG_ERROR(
        LoggerType::Resource, "resource::SaveResourceFile",
        "unable to open file for writing", "path", path);
    return false;
  }

  out_file.write(reinterpret_cast<const schar*>(header), sizeof(header));

  out_file.write(
      reinterpret_cast<const schar*>(file.descr.GetData()),
      file.packed_descr_size);

  out_file.write(
      reinterpret_cast<const schar*>(file.data.GetData()),
      file.packed_data_size);

  CloseFile(out_file);
  if (!out_file) {
    COMET_LOG_ERROR(
        LoggerType::Resource, "resource::SaveResourceFile",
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

bool ReadResourceFileHeader(
    CTStringView path, std::ifstream& in_file, ResourceFile& file) {
  COMET_ASSERT(
      !path.IsEmpty(), "resource::ReadResourceFileHeader", "path is empty");

  if (!OpenFileToReadFrom(path, in_file, true, true)) {
    COMET_LOG_ERROR(
        LoggerType::Resource, "resource::ReadResourceFileHeader",
        "unable to open resource file", "path", path);
    return false;
  }

  const auto file_end{in_file.tellg()};
  in_file.seekg(0);

  if (!ReadHeader(in_file, path, file) ||
      file_end < std::streampos{kHeaderSize}) {
    CloseFile(in_file);
    return false;
  }

  // The descriptor and data must account for the entire rest of the file.
  const auto payload_size{
      static_cast<u64>(file_end - std::streampos{kHeaderSize})};

  if (!ValidateHeader(file) ||
      file.packed_descr_size > payload_size ||
      file.packed_data_size != payload_size - file.packed_descr_size) {
    COMET_LOG_ERROR(
        LoggerType::Resource, "resource::ReadResourceFileHeader",
        "invalid resource header or payload size", "path", path);
    CloseFile(in_file);
    return false;
  }

  return true;
}

bool ReadResourceFilePayload(
    CTStringView path, std::ifstream& in_file, ResourceFile& file) {
  if (file.descr.GetSize() != file.packed_descr_size ||
      file.data.GetSize() != file.packed_data_size) {
    COMET_LOG_ERROR(
        LoggerType::Resource, "resource::ReadResourceFilePayload",
        "resource payload buffers are not sized", "path", path);
    CloseFile(in_file);
    return false;
  }

  in_file.read(
      reinterpret_cast<schar*>(file.descr.GetData()), file.packed_descr_size);
  in_file.read(
      reinterpret_cast<schar*>(file.data.GetData()), file.packed_data_size);

  if (!in_file.good()) {
    COMET_LOG_ERROR(
        LoggerType::Resource, "resource::ReadResourceFilePayload",
        "failed to read resource file payload", "path", path);
    CloseFile(in_file);
    return false;
  }

  CloseFile(in_file);
  return true;
}
}  // namespace resource
}  // namespace comet
