// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/scene/scene_exporter.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <utility>

#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "asset_utils.h"
#include "exporter/prism/prism_exporter.h"
#include "exporter/prism/prism_references.h"
#include "exporter/scene/prefab_expander.h"
#include "exporter/scene/scene_components.h"
#include "exporter/scene/scene_keys.h"
#include "exporter/scene/scene_model_validation.h"
#include "exporter/scene/scene_reader.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
using Json = nlohmann::json;
inline constexpr auto kSceneExtension{COMET_CTSTRING_VIEW("cscene")};
inline constexpr auto kPrefabExtension{COMET_CTSTRING_VIEW("cprefab")};

constexpr schar kExporterLabel[]{"SceneExporter::PopulateFiles"};

bool ReadScene(
    ResourceFilesContext& context, const TString& root, bool is_prefab,
    scene::SceneDocument& document, SceneComponents& custom,
    AssetReferences& inputs) {
  auto& asset{context.asset_descr};
  auto& prefabs{asset.metadata[kCometEditorAssetMetadataKeyScenePrefabAssets]};
  Json source{};
  if (!ExpandPrefabs(
          asset.asset_abs_path, root, is_prefab, context.exporters,
          context.allocator, prefabs, source)) {
    return false;
  }
  if (!custom.Load(
          context.exporters, root, source[scene_key::kSchemas],
          context.allocator, asset.metadata))
    return false;

  return ReadSceneDocument(
      asset.asset_abs_path, source, document, context.allocator, &inputs,
      custom);
}

bool CookScene(
    ResourceFilesContext& context, const TString& root,
    const TString& metadata_root) {
  auto& asset{context.asset_descr};
  const bool is_prefab{GetExtension(asset.asset_abs_path) == kPrefabExtension};
  auto document{scene::GenerateSceneDocument(context.allocator)};
  SceneComponents custom{};
  AssetReferences inputs{root, context.exporters, asset.metadata};
  if (!ReadScene(context, root, is_prefab, document, custom, inputs))
    return false;

  resource::SceneResource cooked{};
  const auto id{resource::GenerateResourceIdFromPath<resource::SceneResource>(
      asset.asset_path)};
  auto validation{scene::SceneValidationResult::Ok()};
  prism::ValidationDiagnostic diagnostic{};
  if (!resource::CookSceneResource(
          document, id, context.allocator, cooked, &validation, &diagnostic)) {
    if (validation.HasError()) {
      return ReportSceneValidationError(
          asset.asset_abs_path, validation.GetError(), diagnostic);
    }
    return false;
  }

  if (!ResolveSceneModels(context, root, metadata_root, document, cooked)) {
    return false;
  }

  asset.metadata[kCometEditorAssetMetadataKeySceneCompilerVersion] =
      kSceneSourceCompilerVersion;
  if (is_prefab) {
    context.source_only = true;
    return true;
  }
  custom.Cook(cooked, context.allocator);
  auto file{resource::PackSceneResource(cooked, context.allocator)};
  if (file.resource_id == resource::kInvalidRawResourceId) return false;
  context.files.PushLast(std::move(file));
  return true;
}
}  // namespace

bool SceneExporter::AreInputsCurrent(const nlohmann::json& metadata) const {
  const auto version{
      metadata.find(kCometEditorAssetMetadataKeySceneCompilerVersion)};
  if (version == metadata.end() || *version != kSceneSourceCompilerVersion) {
    return false;
  }

  const auto root{GetCanonicalPath(GetRootAssetPath())};
  return PrismExporter::InputsMatch(root, metadata) &&
         AssetInputsMatch(
             root, metadata, kCometEditorAssetMetadataKeyScenePrefabAssets);
}

bool SceneExporter::IsCompatible(CTStringView extension) const {
  return extension == kSceneExtension || extension == kPrefabExtension;
}

void SceneExporter::PopulateFiles(ResourceFilesContext& context) const {
  const auto root{GetCanonicalPath(GetRootAssetPath())};
  try {
    if (CookScene(context, root, root_metadata_path_)) return;
    COMET_LOG_ERROR(
        LoggerType::External, kExporterLabel, "invalid scene asset",
        "asset_path", context.asset_descr.asset_abs_path);
  } catch (const Json::exception& error) {
    COMET_LOG_ERROR(
        LoggerType::External, kExporterLabel, "scene JSON processing failed",
        "asset_path", context.asset_descr.asset_abs_path, "error",
        error.what());
  }
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
