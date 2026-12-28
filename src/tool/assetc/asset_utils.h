// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_ASSET_UTILS_H_
#define COMET_TOOL_ASSETC_ASSET_UTILS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <optional>
#include <string>
#include <string_view>
#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core.h"
#include "comet/core/essentials.h"
#include "comet/data.h"

namespace comet {
namespace tool {
namespace assetc {
[[nodiscard]] bool IsRelativeAssetPath(std::string_view path);
[[nodiscard]] std::optional<s64> GetAssetStamp(CTStringView path);
[[nodiscard]] TString TrackAssetInput(const TString& root, const std::string& path,
                                      nlohmann::json& stamps);
[[nodiscard]] bool AssetInputsMatch(const TString& root,
                                    const nlohmann::json& metadata,
                                    std::string_view key);
[[nodiscard]] bool ReadAssetSource(CTStringView path, usize max_size,
                                   Array<schar>& bytes);
[[nodiscard]] bool ReadJsonAsset(CTStringView path, memory::Allocator* allocator,
                                 nlohmann::json& json);

TString GenerateAssetMetadataFilePath(CTStringView asset_file_path);

[[nodiscard]] bool SaveMetadata(CTStringView metadata_file_path,
                                const nlohmann::json& metadata);
nlohmann::json GetMetadata(CTStringView metadata_file_path);
nlohmann::json SetAndGetMetadata(CTStringView metadata_file_path);

bool IsMetadataFile(CTStringView file_path);

inline constexpr auto kSceneExtension{COMET_CTSTRING_VIEW("cscene")};
inline constexpr auto kPrefabExtension{COMET_CTSTRING_VIEW("cprefab")};

[[nodiscard]] inline bool IsSceneAssetExtension(CTStringView extension) {
  return extension == kSceneExtension || extension == kPrefabExtension;
}

inline bool IsModelAssetExtension(CTStringView extension) {
  return extension == COMET_TCHAR("obj") || extension == COMET_TCHAR("fbx") ||
         extension == COMET_TCHAR("dae") || extension == COMET_TCHAR("gltf") ||
         extension == COMET_TCHAR("glb");
}

TString GenerateResourcePath(CTStringView folder_path,
                             resource::RawResourceId resource_id);

namespace internal {
schar* GenerateTmpAssetFiberDebugLabel(CTStringView path, schar* buffer,
                                       usize buffer_len);
}  // namespace internal
}  // namespace assetc
}  // namespace tool
}  // namespace comet

namespace nlohmann {
template <typename T>
comet::Array<T> json_to_array(const json& json_array,
                              comet::memory::Allocator* allocator) {
  comet::Array<T> array{allocator};

  if (!json_array.is_array()) {
    COMET_LOG_ERROR(comet::LoggerType::External, "asset_utils::json_to_array",
                    "json value is not an array", "type",
                    json_array.type_name());
    return array;
  }

  for (const auto& entry : json_array) {
    array.PushLast(entry.get<T>());
  }

  return array;
}

template <typename T>
struct adl_serializer<comet::Array<T>> {
  static comet::Array<T> from_json(const json& json_array,
                                   comet::memory::Allocator* allocator) {
    return json_to_array<T>(json_array, allocator);
  }
};
}  // namespace nlohmann

#ifdef COMET_FIBER_DEBUG_LABEL
#define COMET_ASSET_HANDLE_FIBER_DEBUG_LABEL(path, buffer, buffer_len)         \
  comet::tool::assetc::internal::GenerateTmpAssetFiberDebugLabel(path, buffer, \
                                                                 buffer_len)
#else
#define COMET_ASSET_HANDLE_FIBER_DEBUG_LABEL(path, buffer, buffer_len) nullptr
#endif  // COMET_FIBER_DEBUG_LABEL

#endif  // COMET_TOOL_ASSETC_ASSET_UTILS_H_
