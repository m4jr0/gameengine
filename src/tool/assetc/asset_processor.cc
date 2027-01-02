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
  const auto version{metadata.find(kCometEditorAssetMetadataKeyVersion)};
  if (version == metadata.end() ||
      !version->is_number_unsigned() ||
      *version == 0) {
    return false;
  }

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

bool InputsMatch(const TString& root, const nlohmann::json& metadata) {
  const auto inputs{metadata.find(kAssetInputsKey)};
  const auto content{metadata.find(kContentInputsKey)};
  if (inputs == metadata.end()) return content == metadata.end();

  // Refresh older cooks once. A content edge must also have a source stamp.
  if (content == metadata.end() || !content->is_object()) return false;
  for (const auto& [path, saved] : content->items()) {
    if (!saved.is_number_unsigned() || !inputs->contains(path)) return false;
  }

  return AssetInputsMatch(root, metadata, kAssetInputsKey);
}
}  // namespace

AssetProcessor::AssetProcessor(const CookConfig& config)
    : config_{config},
      exporters_{
          config.registrations, config.bindings, &config.allocator,
          config.paths},
      results_{&config.allocator} {}

bool AssetProcessor::Refresh() {
  results_.Clear();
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
            current.processor.RefreshAsset(path, relative_path, 0)};
        if (refreshed.state == State::Updated) current.updated = true;
        if (refreshed.state == State::Failed) current.success = false;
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
    CTStringView asset_abs_path, CTStringView asset_path, usize depth) {
  // A raw sidecar has only its source stamp. Zero is reserved for this case.
  const auto* exporter{exporters_.FindByExtension(GetExtension(asset_path))};
  if (!exporter) return {State::Unchanged};

  const TString key{asset_path.GetCTStr(), asset_path.GetLength()};
  if (const auto* prior{results_.TryGet(key)}) {
    if (prior->state != State::Visiting) return *prior;
    COMET_LOG_ERROR(
        LoggerType::External, "AssetProcessor::RefreshAsset",
        "content dependency cycle", "asset_path", asset_path);
    return {State::Failed};
  }

  // Bound the number of pending exports held on the cook fiber.
  constexpr usize kMaxContentDepth{64};
  if (depth >= kMaxContentDepth) {
    COMET_LOG_ERROR(
        LoggerType::External, "AssetProcessor::RefreshAsset",
        "content dependency depth exceeded", "asset_path", asset_path);
    return {State::Failed};
  }

  results_.Set(key, RefreshResult{});
  const auto result{RefreshSource(*exporter, asset_abs_path, key, depth)};
  // A recursive visit can grow the map, so look up the slot again.
  results_.Get(key) = result;
  return result;
}

AssetProcessor::State AssetProcessor::RefreshContent(
    nlohmann::json& metadata, usize depth) {
  const auto content{metadata.find(kContentInputsKey)};
  if (content == metadata.end()) return State::Unchanged;

  auto state{State::Unchanged};
  for (auto& [path, saved] : content->items()) {
    // TrackAssetInput and InputsMatch have already validated each path
    // against the root. Reference-only paths never enter this traversal.
    const auto relative{GetPathFromUtf8(path.c_str())};
    const auto child{
        RefreshAsset(config_.paths.asset_path / relative, relative, depth + 1)};
    if (child.state == State::Failed) {
      COMET_LOG_ERROR(
          LoggerType::External, "AssetProcessor::RefreshContent",
          "content dependency failed", "path", path.c_str());
      return State::Failed;
    }

    // Persist the version as well as checking this run. An earlier cook
    // may have published the child and failed before publishing its parent.
    if (child.state == State::Updated || saved != child.version) {
      state = State::Updated;
      saved = child.version;
    }
  }
  return state;
}

AssetProcessor::RefreshResult AssetProcessor::RefreshSource(
    const AssetExporter& exporter, CTStringView asset_abs_path,
    const TString& asset_path, usize depth) {
  auto metadata_path{GenerateAssetMetadataFilePath(
      config_.paths.GetMetadataRoot() / asset_path)};

  // A changed source may have removed an edge, including a former cycle.
  // Only follow the old graph when the source and its direct inputs match.
  if (!config_.force && Exists(metadata_path)) {
    auto metadata = GetMetadata(metadata_path);
    if (!IsRefreshNeeded(exporter, asset_abs_path, metadata_path, metadata)) {
      const auto state{RefreshContent(metadata, depth)};
      if (state == State::Failed) return {State::Failed};
      if (state == State::Unchanged) {
        return {
            state, metadata[kCometEditorAssetMetadataKeyVersion].get<u64>()};
      }
    }
  }

  ResourceFilesContext context{
      exporters_, config_.paths.asset_path, &config_.allocator};
  context.user_data = config_.user_data;
  auto& descr{context.asset_descr};
  descr.asset_abs_path = asset_abs_path;
  Clean(descr.asset_abs_path);
  descr.asset_path = asset_path;
  descr.metadata_path = std::move(metadata_path);

  // Finish all exporter jobs before walking newly discovered edges. A
  // cycle or failed child leaves this asset's last good files untouched.
  if (!exporter.Prepare(context)) return {State::Failed};
  if (RefreshContent(descr.metadata, depth) == State::Failed) {
    return {State::Failed};
  }
  if (!exporter.Publish(context)) return {State::Failed};
  return {
      State::Updated,
      descr.metadata[kCometEditorAssetMetadataKeyVersion].get<u64>()};
}

bool AssetProcessor::IsRefreshNeeded(
    const AssetExporter& exporter, CTStringView asset_abs_path,
    CTStringView metadata_file_path,
    const nlohmann::json& existing_metadata) const {
  if (!SourceMatches(asset_abs_path, existing_metadata) ||
      !InputsMatch(config_.paths.asset_path, existing_metadata) ||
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
