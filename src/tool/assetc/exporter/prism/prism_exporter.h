// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_EXPORTER_H_
#define COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_EXPORTER_H_

#include "exporter/asset_exporter.h"

namespace comet::tool::assetc {
class PrismExporter final : public AssetExporter {
 public:
  PrismExporter() { compression_mode_ = resource::CompressionMode::None; }
  [[nodiscard]] static bool InputsMatch(
      CTStringView source, CTStringView root, const nlohmann::json& metadata);
  bool IsCompatible(CTStringView extension) const override;

 protected:
  void PopulateFiles(ResourceFilesContext& context) const override;
};
}  // namespace comet::tool::assetc

#endif  // COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_EXPORTER_H_
