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
#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "asset.h"
#include "asset_utils.h"
#include "comet/data/resource/resource_file.h"
#include "exporter/prism/comet_bindings.h"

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
  if (layout == metadata.end() || *layout != kResourceLayoutRevision)
    return false;

  const auto stamp{GetAssetStamp(source)};
  const auto saved{metadata.find(kSourceStampKey)};
  return stamp && saved != metadata.end() && saved->is_number_integer() &&
         *saved == *stamp;
}
}  // namespace

void AssetProcessor::Initialize(const AssetcConfig& config) {
  COMET_ASSERT(!is_initialized_, "AssetProcessor::Initialize",
               "asset manager is already initialized");
  COMET_ASSERT(
      config.bindings != nullptr, "AssetProcessor::Initialize",
      "Prism bindings are null");
  COMET_ASSERT(config.allocator != nullptr, "AssetProcessor::Initialize",
               "allocator is null");

  allocator_ = config.allocator;
  user_data_ = config.user_data;
  is_force_refresh_ = config.force;

  root_asset_path_ = config.asset_root;
  Clean(root_asset_path_);

  root_resource_path_ = config.resource_root;
  Clean(root_resource_path_);

  root_metadata_path_ =
      config.metadata_root.IsEmpty() ? config.asset_root : config.metadata_root;
  Clean(root_metadata_path_);

  exporters_.Initialize(
      config.registrations, *config.bindings, allocator_, root_asset_path_,
      root_resource_path_, root_metadata_path_);
  is_initialized_ = true;
}

void AssetProcessor::Shutdown() {
  if (!is_initialized_) {
    return;
  }

  exporters_.Shutdown();
  root_asset_path_.Release();
  root_resource_path_.Release();
  root_metadata_path_.Release();

  user_data_ = nullptr;
  allocator_ = nullptr;
  is_force_refresh_ = false;
  is_initialized_ = false;
}

bool AssetProcessor::Refresh() {
  struct RefreshContext {
    AssetProcessor& processor;
    bool updated{false};
    bool success{true};
  } context{*this};

  const auto scanned{ForEachDirectoryEntryRecursively(
      root_asset_path_, kDirectoryEntryFlagBitsFile,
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
    COMET_LOG_ERROR(LoggerType::External, "AssetProcessor::Refresh",
                    "could not scan asset inputs", "asset_path",
                    root_asset_path_);
    return false;
  }

  const auto library_meta_path{root_metadata_path_ /
                               COMET_TCHAR("library.meta")};

  // Only advance the library version when an exporter published an update.
  if (!context.updated && (!context.success || Exists(library_meta_path))) {
    return context.success;
  }

  return SaveMetadata(library_meta_path,
                      SetAndGetMetadata(library_meta_path)) &&
         context.success;
}

const TString& AssetProcessor::GetAssetsRootPath() const noexcept {
  return root_asset_path_;
}

const TString& AssetProcessor::GetResourcesRootPath() const noexcept {
  return root_resource_path_;
}

AssetProcessor::RefreshResult AssetProcessor::RefreshAsset(
    CTStringView asset_abs_path, CTStringView asset_path) {
  if (IsMetadataFile(asset_abs_path)) {
    return RefreshResult::Unchanged;
  }

  // Sidecars can be dependencies without producing resources of their own.
  const auto* exporter{exporters_.FindByExtension(GetExtension(asset_abs_path))};
  if (!exporter) return RefreshResult::Unchanged;

  const auto metadata_path{
      GenerateAssetMetadataFilePath(root_metadata_path_ / asset_path)};

  if (!IsRefreshNeeded(*exporter, asset_abs_path, metadata_path)) {
    return RefreshResult::Unchanged;
  }

  AssetExportDescr descr{
      .asset_abs_path = asset_abs_path.GetCTStr(),
      .asset_path = asset_path.GetCTStr(),
      .metadata_path = metadata_path.GetCTStr(),
      .allocator = allocator_,
      .user_data = user_data_,
  };

  return exporter->Process(descr, exporters_) ? RefreshResult::Updated
                                  : RefreshResult::Failed;
}

bool AssetProcessor::IsRefreshNeeded(
    const AssetExporter& exporter, CTStringView asset_abs_path,
    CTStringView metadata_file_path) const {
  if (is_force_refresh_ || asset_abs_path == root_asset_path_ ||
      !Exists(metadata_file_path)) {
    return true;
  }

  // Brace initialization would wrap the JSON object in an array.
  const auto existing_metadata = GetMetadata(metadata_file_path);
  if (!SourceMatches(asset_abs_path, existing_metadata) ||
      (existing_metadata.contains(kAssetInputsKey) &&
       !AssetInputsMatch(
           root_asset_path_, existing_metadata, kAssetInputsKey)) ||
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
    COMET_LOG_WARNING(LoggerType::External, "AssetProcessor::IsRefreshNeeded",
                      "resource files metadata is not an array",
                      "metadata_path", metadata_file_path);
    return true;
  }

  TString item_abs_path{};
  item_abs_path.Reserve(kMaxPathLength);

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
    item_abs_path /= root_resource_path_;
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
