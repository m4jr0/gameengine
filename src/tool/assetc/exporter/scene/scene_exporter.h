// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_EXPORTER_H_
#define COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_EXPORTER_H_

#include "comet/tool/assetc/asset_exporter.h"

namespace comet {
namespace tool {
namespace assetc {
class SceneExporter : public AssetExporter {
 public:
  static constexpr std::string_view kReferenceKind{"scene"};
  static constexpr CTStringView kPrefabExtension{COMET_TCHAR("cprefab")};
  static constexpr CTStringView kExtensions[]{
      COMET_TCHAR("cscene"), kPrefabExtension};

  [[nodiscard]] static constexpr AssetTypes DescribeAssetTypes(
      CTStringView extension) {
    return {
        .source = IsSameExtension(extension, kPrefabExtension) ? asset::kPrefab
                                                               : asset::kScene};
  }

  SceneExporter() { compression_mode_ = resource::CompressionMode::None; }

  [[nodiscard]] bool AreInputsCurrent(
      const nlohmann::json& metadata) const override;

 protected:
  void PopulateFiles(ResourceFilesContext& context) const override;
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_EXPORTER_H_
