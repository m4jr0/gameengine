// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "asset_processor.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <utility>

#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "asset.h"
#include "asset_utils.h"
#include "comet/data/resource/resource_file.h"
#include "exporter/prism/comet_bindings.h"
#include "exporter/prism/prism_references.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
bool SourceMatches(CTStringView source, const nlohmann::json& metadata) {
  const auto format{metadata.find(kResourceFileVersionKey)};
  if (format == metadata.end() || *format != resource::kResourceFileVersion) {
    return false;
  }

  const auto layout{metadata.find(kCometEditorAssetMetadataKeyResourceLayout)};
  if (layout == metadata.end() || *layout != kResourceLayoutRevision) {
    return false;
  }

  const auto stamp{GetAssetStamp(source)};
  const auto saved{metadata.find(kSourceStampKey)};
  return stamp &&
         saved != metadata.end() &&
         saved->is_number_integer() &&
         *saved == *stamp;
}
}  // namespace

AssetProcessor::AssetProcessor(const CookConfig& config)
    : config_{config},
      exporters_{
          config.registrations, config.bindings, &config.allocator,
          config.paths} {}

bool AssetProcessor::Refresh() {
  struct RefreshContext {
    AssetProcessor& processor;
    bool updated{false};
    bool success{true};
  } context{*this};

  const auto scanned{ForEachDirectoryEntryRecursively(
      config_.paths.asset_path, kDirectoryEntryFlagBitsFile,
      [](CTStringView path, CTStringView relative_path, DirectoryEntryFlagBits,
         void* user_context) {
        auto& current{*static_cast<RefreshContext*>(user_context)};
        const auto refreshed{
            current.processor.RefreshAsset(path, relative_path)};
        if (refreshed == RefreshResult::Updated) current.updated = true;
        if (refreshed == RefreshResult::Failed) current.success = false;
      },
      &context)};

  if (!scanned) {
    COMET_LOG_ERROR(
        LoggerType::External, "AssetProcessor::Refresh",
        "could not scan asset inputs", "asset_path", config_.paths.asset_path);
    return false;
  }

  const auto library_meta_path{
      config_.paths.GetMetadataRoot() / COMET_TCHAR("library.meta")};

  // Only advance the library version when an exporter published an update.
  if (!context.updated && (!context.success || Exists(library_meta_path))) {
    return context.success;
  }

  return SaveMetadata(
             library_meta_path, SetAndGetMetadata(library_meta_path)) &&
         context.success;
}

AssetProcessor::RefreshResult AssetProcessor::RefreshAsset(
    CTStringView asset_abs_path, CTStringView asset_path) {
  // Metadata extensions are reserved at registration. Sidecars without
  // an exporter can still participate in dependency tracking.
  const auto* exporter{
      exporters_.FindByExtension(GetExtension(asset_abs_path))};
  if (!exporter) return RefreshResult::Unchanged;

  auto metadata_path{GenerateAssetMetadataFilePath(
      config_.paths.GetMetadataRoot() / asset_path)};

  if (!IsRefreshNeeded(*exporter, asset_abs_path, metadata_path)) {
    return RefreshResult::Unchanged;
  }

  ResourceFilesContext context{
      exporters_, config_.paths.asset_path, &config_.allocator};
  context.user_data = config_.user_data;
  auto& descr{context.asset_descr};
  descr.asset_abs_path = asset_abs_path;
  Clean(descr.asset_abs_path);
  descr.asset_path = asset_path;
  descr.metadata_path = std::move(metadata_path);
  return exporter->Process(context) ? RefreshResult::Updated
                                    : RefreshResult::Failed;
}

bool AssetProcessor::IsRefreshNeeded(
    const AssetExporter& exporter, CTStringView asset_abs_path,
    CTStringView metadata_file_path) const {
  if (config_.force || !Exists(metadata_file_path)) {
    return true;
  }

  // Brace initialization would wrap the JSON object in an array.
  const auto existing_metadata = GetMetadata(metadata_file_path);
  if (!SourceMatches(asset_abs_path, existing_metadata) ||
      (existing_metadata.contains(kAssetInputsKey) &&
       !AssetInputsMatch(
           config_.paths.asset_path, existing_metadata, kAssetInputsKey)) ||
      !AssetReferences::AreTypesCurrent(exporters_, existing_metadata) ||
      !AreCodecsCurrent(exporters_.GetBindings(), existing_metadata) ||
      !exporter.AreInputsCurrent(existing_metadata)) {
    return true;
  }

  if (!existing_metadata.contains(kCometEditorAssetMetadataKeyResourceFiles)) {
    return true;
  }

  const auto& resource_files{
      existing_metadata[kCometEditorAssetMetadataKeyResourceFiles]};

  if (!resource_files.is_array()) {
    COMET_LOG_WARNING(
        LoggerType::External, "AssetProcessor::IsRefreshNeeded",
        "resource files metadata is not an array", "metadata_path",
        metadata_file_path);
    return true;
  }

  TString item_abs_path{};

  for (const auto& item : resource_files) {
    if (!item.is_string()) {
      return true;
    }

    const auto& path_str{item.get_ref<const std::string&>()};

    if (path_str.size() > kMaxPathLength ||
        path_str.find('\0') != std::string::npos) {
      return true;
    }

    const auto native_path{GetPathFromUtf8(path_str.c_str())};

    if (native_path.IsEmpty()) {
      return true;
    }

    item_abs_path.Clear();
    item_abs_path /= config_.paths.resource_path;
    item_abs_path /= native_path;

    if (!Exists(item_abs_path)) {
      return true;
    }
  }

  return false;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
