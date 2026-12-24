// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Header. /////////////////////////////////////////////////////////////////////
#include "asset_processor.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <string>

#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "asset_utils.h"
#include "exporter/model/model_exporter.h"
#include "exporter/prism/prism_exporter.h"
#include "exporter/scene/scene_exporter.h"
#include "exporter/shader/shader_exporter.h"
#include "exporter/shader/shader_module_exporter.h"
#include "exporter/texture/texture_exporter.h"

namespace comet {
namespace tool {
namespace assetc {
void AssetProcessor::Initialize(const AssetcConfig& config) {
  COMET_ASSERT(!is_initialized_, "AssetProcessor::Initialize",
               "asset manager is already initialized");
  COMET_ASSERT(config.allocator != nullptr, "AssetProcessor::Initialize",
               "allocator is null");

  allocator_ = config.allocator;
  is_force_refresh_ = config.force;

  root_asset_path_ = config.asset_root;
  Clean(root_asset_path_);

  root_resource_path_ = config.resource_root;
  Clean(root_resource_path_);

  root_metadata_path_ =
      config.metadata_root.IsEmpty() ? config.asset_root : config.metadata_root;
  Clean(root_metadata_path_);

  exporters_ = Array<memory::UniquePtr<AssetExporter>>{allocator_};
  exporters_.Reserve(6);
  exporters_.PushLast(memory::UniquePtr<PrismExporter>{new PrismExporter{}});
  exporters_.PushLast(memory::UniquePtr<SceneExporter>{new SceneExporter{}});
  exporters_.PushLast(memory::UniquePtr<ModelExporter>{new ModelExporter{}});
  exporters_.PushLast(memory::UniquePtr<ShaderExporter>{new ShaderExporter{}});
  exporters_.PushLast(
      memory::UniquePtr<ShaderModuleExporter>{new ShaderModuleExporter{}});
  exporters_.PushLast(
      memory::UniquePtr<TextureExporter>{new TextureExporter{}});

  for (const auto& exporter : exporters_) {
    exporter->SetRootResourcePath(root_resource_path_);
    exporter->SetRootAssetPath(root_asset_path_);
    exporter->SetRootMetadataPath(root_metadata_path_);
  }

  is_initialized_ = true;
}

void AssetProcessor::Shutdown() {
  if (!is_initialized_) {
    return;
  }

  exporters_.Release();
  root_asset_path_.Release();
  root_resource_path_.Release();
  root_metadata_path_.Release();

  allocator_ = nullptr;
  is_force_refresh_ = false;
  is_initialized_ = false;
}

bool AssetProcessor::Refresh() {
  struct RefreshContext {
    AssetProcessor& processor;
    bool success{true};
  } context{*this};

  const auto scanned{ForEachDirectoryEntryRecursively(
      root_asset_path_, kDirectoryEntryFlagBitsFile,
      [](CTStringView path, CTStringView relative_path, DirectoryEntryFlagBits,
         void* user_context) {
        auto& current{*static_cast<RefreshContext*>(user_context)};
        const auto refreshed{
            current.processor.RefreshAsset(path, relative_path)};
        current.success = refreshed && current.success;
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

bool AssetProcessor::RefreshAsset(CTStringView asset_abs_path,
                                  CTStringView asset_path) {
  if (IsMetadataFile(asset_abs_path)) {
    return true;
  }

  const auto metadata_path{
      GenerateAssetMetadataFilePath(root_metadata_path_ / asset_path)};

  if (!IsRefreshNeeded(asset_abs_path, metadata_path)) {
    return true;
  }

  AssetExportDescr descr{
      .asset_abs_path = asset_abs_path.GetCTStr(),
      .asset_path = asset_path.GetCTStr(),
      .metadata_path = metadata_path.GetCTStr(),
      .allocator = allocator_,
  };

  for (const auto& exporter : exporters_) {
    if (exporter->IsCompatible(GetExtension(asset_abs_path))) {
      return exporter->Process(descr);
    }
  }

  // Model sidecars and other files can be inputs to an exporter without
  // producing resources of their own.
  return true;
}

bool AssetProcessor::IsRefreshNeeded(CTStringView asset_abs_path,
                                     CTStringView metadata_file_path) const {
  if (is_force_refresh_ || asset_abs_path == root_asset_path_ ||
      !Exists(metadata_file_path)) {
    return true;
  }

  const auto existing_metadata = GetMetadata(metadata_file_path);
  if (existing_metadata.value(kCometEditorAssetMetadataKeyResourceLayout,
                              0u) != kResourceLayoutRevision) {
    return true;
  }
  if (IsModelAssetExtension(GetExtension(asset_abs_path)) &&
      (!existing_metadata.contains(kMeshIdentityKey) ||
       existing_metadata.value(kCometEditorAssetMetadataKeyModelResourceVersion,
                               0u) != resource::kModelResourceVersion)) {
    return true;
  }

  const auto extension{GetExtension(asset_abs_path)};
  const bool scene_source{extension == COMET_TCHAR("cscene") ||
                          extension == COMET_TCHAR("cprefab")};
  if (scene_source &&
      existing_metadata.value(kCometEditorAssetMetadataKeySceneCompilerVersion,
                              0u) != kSceneSourceCompilerVersion) {
    return true;
  }

  const auto update_time{existing_metadata.value(
      kCometEditorAssetMetadataKeyUpdateTime, static_cast<f64>(-1))};

  const auto modification_time{GetLastModificationTime(asset_abs_path)};

  if (update_time <= modification_time) {
    return true;
  }

  if (extension == COMET_TCHAR("cdata") &&
      !PrismExporter::InputsMatch(asset_abs_path, root_asset_path_, existing_metadata)) {
    return true;
  }

  // Revalidate scenes and prefabs when any transitive prefab or referenced
  // model source changes or disappears.
  if (scene_source) {
    const auto root{GetCanonicalPath(root_asset_path_)};
    for (const auto key : {kCometEditorAssetMetadataKeySceneMeshAssets,
                           kCometEditorAssetMetadataKeyScenePrefabAssets}) {
      const auto assets{existing_metadata.find(key)};
      if (assets == existing_metadata.end() || !assets->is_array()) return true;
      for (const auto& asset : *assets) {
        if (!asset.is_string()) return true;
        const auto& path{asset.get_ref<const std::string&>()};
        if (path.empty() || path.find('\0') != std::string::npos ||
            path.size() > kMaxPathLength) return true;
        const auto native_path{GetPathFromUtf8(path.c_str())};
        if (native_path.IsEmpty()) return true;
        const auto full_path{GetCanonicalPath(root_asset_path_ / native_path)};
        if (!IsPathWithin(full_path, root) || !IsFile(full_path) ||
            update_time <= GetLastModificationTime(full_path)) return true;
      }
    }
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
