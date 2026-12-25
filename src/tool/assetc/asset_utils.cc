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
#include <filesystem>
#include <fstream>
#include <set>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "asset.h"

namespace comet {
namespace tool {
namespace assetc {
bool IsRelativeAssetPath(std::string_view path) {
  if (path.empty() ||
      path.size() > kMaxPathLength ||
      path.find_first_of("\\:") != std::string_view::npos ||
      path.find('\0') != std::string_view::npos)
    return false;
  usize start{0};
  for (usize i{0}; i <= path.size(); ++i) {
    if (i != path.size() && path[i] != '/') continue;
    const auto part{path.substr(start, i - start)};
    if (part.empty() || part == "." || part == "..") return false;
    start = i + 1;
  }
  return true;
}

// Preserve filesystem precision. Comparing whole seconds against the cook
// time misses edits in the same second and files restored from older copies.
std::optional<s64> GetAssetStamp(CTStringView path) {
  std::error_code error{};
  const auto time{std::filesystem::last_write_time(path.GetCTStr(), error)};
  if (error) return {};
  return time.time_since_epoch().count();
}

namespace {
TString ResolveAssetInput(const TString& root, const std::string& path) {
  if (!IsRelativeAssetPath(path)) return {};
  const auto relative{GetPathFromUtf8(path.c_str())};
  if (relative.IsEmpty()) return {};
  auto file{GetCanonicalPath(root / relative)};
  if (!IsPathWithin(file, root) || !IsFile(file)) return {};
  return file;
}
}  // namespace

TString TrackAssetInput(const TString& root, const std::string& path,
                        nlohmann::json& stamps) {
  auto file{ResolveAssetInput(root, path)};
  if (file.IsEmpty()) return {};
  const auto stamp{GetAssetStamp(file)};
  if (!stamp) return {};
  // Reject a moving dependency shared by multiple prefab instances.
  const auto previous{stamps.find(path)};
  if (previous != stamps.end() && *previous != *stamp) return {};
  stamps[path] = *stamp;
  return file;
}

bool AssetInputsMatch(const TString& root, const nlohmann::json& metadata,
                      std::string_view key) {
  const auto inputs{metadata.find(key)};
  if (inputs == metadata.end() || !inputs->is_object()) return false;
  for (const auto& [path, saved] : inputs->items()) {
    const auto file{ResolveAssetInput(root, path)};
    if (file.IsEmpty() || !saved.is_number_integer()) return false;
    const auto stamp{GetAssetStamp(file)};
    if (!stamp || *stamp != saved) return false;
  }
  return true;
}

bool ReadAssetSource(CTStringView path, usize max_size, Array<schar>& bytes) {
  struct ReadParams {
    CTStringView path;
    std::ifstream stream{};
    usize max_size;
    usize size{0};
    Array<schar>* bytes{nullptr};
    bool read{false};
  } params{path, {}, max_size, 0, &bytes, false};
  auto& scheduler{job::Scheduler::Get()};
  {
    job::CounterGuard guard{};
    scheduler.KickAndWait(
        job::GenerateIOJobDescr(
            [](job::IOJobParamsHandle handle) {
              auto& params{*static_cast<ReadParams*>(handle)};
              if (!OpenFileToReadFrom(params.path, params.stream, true, true))
                return;
              const auto size{params.stream.tellg()};
              if (size <= std::streampos{0} ||
                  size > std::streampos{
                             static_cast<std::streamoff>(params.max_size)}) {
                CloseFile(params.stream);
                return;
              }
              params.size = static_cast<usize>(size);
            },
            &params, guard.GetCounter()));
  }
  if (params.size != 0) {
    bytes.Resize(params.size);
    job::CounterGuard guard{};
    scheduler.KickAndWait(
        job::GenerateIOJobDescr(
            [](job::IOJobParamsHandle handle) {
              auto& params{*static_cast<ReadParams*>(handle)};
              params.stream.seekg(0);
              params.stream.read(
                  params.bytes->GetData(),
                  static_cast<std::streamsize>(params.size));
              params.read = params.stream.good();
              CloseFile(params.stream);
            },
            &params, guard.GetCounter()));
  }

  return params.read;
}

bool ReadJsonAsset(
    CTStringView path, memory::Allocator* allocator, nlohmann::json& json) {
  using Json = nlohmann::json;
  constexpr usize kMaxSourceSize{128 * 1024 * 1024};
  Array<schar> bytes{allocator};
  if (!ReadAssetSource(path, kMaxSourceSize, bytes)) return false;
  bool duplicate{false};
  std::vector<std::set<Json::string_t>> keys{};
  const auto callback = [&](int, Json::parse_event_t event, Json& value) {
    if (event == Json::parse_event_t::object_start)
      keys.emplace_back();
    else if (event == Json::parse_event_t::object_end)
      keys.pop_back();
    else if (
        event == Json::parse_event_t::key &&
        !keys.back().insert(value.get<Json::string_t>()).second)
      duplicate = true;
    return true;
  };
  json = Json::parse(
      bytes.GetData(), bytes.GetData() + bytes.GetSize(), callback, false);
  return !duplicate && !json.is_discarded();
}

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
