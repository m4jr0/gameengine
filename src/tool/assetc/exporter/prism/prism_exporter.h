// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_EXPORTER_H_
#define COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_EXPORTER_H_

#include <string>
#include <vector>

#include "exporter/asset_exporter.h"
#include "prism/schema/registry.h"

namespace comet::tool::assetc {
class PrismExporter final : public AssetExporter {
 public:
  PrismExporter() { compression_mode_ = resource::CompressionMode::None; }
  [[nodiscard]] static bool InputsMatch(
      CTStringView source, CTStringView root, const nlohmann::json& metadata);
  [[nodiscard]] static bool SchemasMatch(
      CTStringView root, const nlohmann::json& metadata);
  [[nodiscard]] static bool LoadSchemas(
      const TString& root, const nlohmann::json& paths,
      memory::Allocator* allocator, prism::schema::Registry& registry,
      nlohmann::json& metadata, std::string& error);
  [[nodiscard]] static bool EncodeValue(
      const prism::schema::Registry& registry, const std::string& name,
      const nlohmann::json& source, std::vector<u8>& payload,
      std::string& error);
  bool IsCompatible(CTStringView extension) const override;

 protected:
  void PopulateFiles(ResourceFilesContext& context) const override;
};
}  // namespace comet::tool::assetc

#endif  // COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_EXPORTER_H_
