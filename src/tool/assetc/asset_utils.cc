// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "asset_utils.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <fstream>
////////////////////////////////////////////////////////////////////////////////

#include "asset.h"

namespace comet {
namespace tool {
namespace assetc {
TString GenerateAssetMetadataFilePath(CTStringView asset_file_path) {
  if (IsEmpty(asset_file_path)) {
    return {};
  }

  // + 1 to add the dot.
  const auto total_len{asset_file_path.GetLength() +
                       kCometEditorAssetMetadataFileExtension.GetLength() + 1};
  TString path{};
  path.Resize(total_len);
  COMET_DISALLOW_STR_ALLOC(path);

  for (usize i{0}; i < asset_file_path.GetLength(); ++i) {
    path[i] = asset_file_path[i];
  }

  path[asset_file_path.GetLength()] = COMET_TCHAR('.');

  for (usize i{0}; i < kCometEditorAssetMetadataFileExtension.GetLength();
       ++i) {
    path[i + asset_file_path.GetLength() + 1] =
        kCometEditorAssetMetadataFileExtension[i];
  }

  return path;
}

bool SaveMetadata(CTStringView metadata_file_path,
                  const nlohmann::json& metadata) {
  const auto parent{GetParentPath(metadata_file_path)};
  const auto parent_ready{parent.IsEmpty() || IsDirectory(parent) ||
                          CreateDirectory(parent, true)};
  std::ofstream output;

  if (parent_ready &&
      OpenFileToWriteTo(metadata_file_path, output, false, true) &&
      output.is_open()) {
    output << metadata.dump(kCometEditorAssetMetadataIndent);
    CloseFile(output);

    if (output) {
      return true;
    }
  }

  COMET_LOG_ERROR(LoggerType::External, "asset_utils::SaveMetadata",
                  "metadata file save failed", "metadata_path",
                  metadata_file_path);
  return false;
}

nlohmann::json GetMetadata(CTStringView metadata_file_path) {
  if (!IsFile(metadata_file_path)) {
    // We have to use () here, with {} the wrong type (array) is set.
    return nlohmann::json(nlohmann::json::value_t::object);
  }

  try {
    std::ifstream input;

    if (!OpenFileToReadFrom(metadata_file_path, input)) {
      COMET_LOG_ERROR(LoggerType::External, "asset_utils::GetMetadata",
                      "metadata file open failed", "metadata_path",
                      metadata_file_path);
      return nlohmann::json(nlohmann::json::value_t::object);
    }

    auto metadata = nlohmann::json::parse(input);
    if (metadata.is_object()) {
      return metadata;
    }
    COMET_LOG_WARNING(LoggerType::External, "asset_utils::GetMetadata",
                      "metadata is not an object", "metadata_path",
                      metadata_file_path);
  } catch (const nlohmann::json::exception& error) {
    COMET_LOG_ERROR(LoggerType::External, "asset_utils::GetMetadata",
                    "json processing failed", "metadata_path",
                    metadata_file_path, "error", error.what());
  }

  // Same here.
  return nlohmann::json(nlohmann::json::value_t::object);
}

nlohmann::json SetAndGetMetadata(CTStringView metadata_file_path) {
  // We must use assignment here to prevent a bug with GCC where the generated
  // type is an array (which is wrong).
  auto metadata = GetMetadata(metadata_file_path);
  const auto update_time{time::GetNow()};
  f64 creation_time{0};
  usize file_version{0};

  try {
    creation_time =
        metadata.value(kCometEditorAssetMetadataKeyCreationTime, update_time);
    file_version =
        metadata.value(kCometEditorAssetMetadataKeyVersion, file_version);
  } catch (const nlohmann::json::exception& error) {
    COMET_LOG_ERROR(LoggerType::External, "asset_utils::SetAndGetMetadata",
                    "json processing failed, resetting metadata",
                    "metadata_path", metadata_file_path, "error", error.what());
    metadata = nlohmann::json{};
  }

  metadata[kCometEditorAssetMetadataKeyCreationTime] = creation_time;
  metadata[kCometEditorAssetMetadataKeyUpdateTime] = update_time;
  metadata[kCometEditorAssetMetadataKeyVersion] = file_version + 1;
  metadata[kCometEditorAssetCometVersion] = version::GetVersionStr();

  return metadata;
}

bool IsMetadataFile(CTStringView file_path) {
  return GetExtension(file_path) == kCometEditorAssetMetadataFileExtension;
}

TString GenerateResourcePath(CTStringView folder_path,
                             resource::RawResourceId resource_id) {
  constexpr auto kResourceIdPathBufferSize{
      GetCharCount<resource::RawResourceId>() + 1};
  tchar resource_id_path[kResourceIdPathBufferSize];
  usize resource_id_path_len;
  ConvertToStr(resource_id, resource_id_path, kResourceIdPathBufferSize,
               &resource_id_path_len);
  return folder_path / resource_id_path;
}

namespace internal {
schar* GenerateTmpAssetFiberDebugLabel(CTStringView path, schar* buffer,
                                       usize buffer_len) {
  const auto name{GetName(path)};
  const auto len{math::Min(buffer_len, name.GetLength())};
  Copy(buffer, name.GetCTStr(), len);
  buffer[len] = '\0';
  return buffer;
}
}  // namespace internal
}  // namespace assetc
}  // namespace tool
}  // namespace comet
