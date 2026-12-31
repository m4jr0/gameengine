// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_ASSET_H_
#define COMET_TOOL_ASSETC_ASSET_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core.h"
#include "comet/core/essentials.h"

using namespace std::literals;

namespace comet {
namespace tool {
namespace assetc {
constexpr unsigned short kCometEditorAssetMetadataIndent{2};
static constexpr auto kCometEditorAssetMetadataFileExtension{
    COMET_CTSTRING_VIEW("meta")};
static constexpr auto kCometEditorAssetFolderMetadataFileExtension{
    COMET_CTSTRING_VIEW("dir.meta")};

static constexpr auto kCometResourceCompressionModeNone{"none"sv};
static constexpr auto kCometResourceCompressionModeLz4{"lz4"sv};

static constexpr auto kCometEditorAssetCometVersion{"comet_version"sv};
static constexpr auto kCometEditorAssetMetadataKeyVersion{"asset_version"sv};
static constexpr auto kCometEditorAssetMetadataKeyCreationTime{
    "creation_time"sv};
static constexpr auto kCometEditorAssetMetadataKeyUpdateTime{"update_time"sv};
static constexpr auto kCometEditorAssetMetadataKeyCompressionMode{
    "compression_mode"sv};
// Track the file header separately from changes to the serialized records.
inline constexpr auto kResourceFileVersionKey{"resource_file_version"};
inline constexpr u32 kResourceLayoutRevision{2};
static constexpr auto kCometEditorAssetMetadataKeyResourceLayout{
    "resource_layout"sv};
inline constexpr auto kAssetInputsKey{"asset_inputs"};
inline constexpr auto kSourceStampKey{"source_stamp"};
inline constexpr auto kPrismSchemasKey{"prism_schemas"};
// Source compiler version is independent of the cooked binary layout.
inline constexpr u32 kSceneSourceCompilerVersion{4};
static constexpr auto kCometEditorAssetMetadataKeySceneCompilerVersion{
    "scene_compiler_version"sv};
static constexpr auto kCometEditorAssetMetadataKeyScenePrefabAssets{
    "scene_prefab_assets"sv};
static constexpr auto kCometEditorAssetMetadataKeyResourceFiles{
    "resource_files"sv};

inline constexpr auto kMeshIdentityKey{"mesh_identity"};

struct AssetDescr {
  TString asset_abs_path{};
  TString asset_path{};
  TString metadata_path{};
  nlohmann::json metadata{};
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_ASSET_H_
