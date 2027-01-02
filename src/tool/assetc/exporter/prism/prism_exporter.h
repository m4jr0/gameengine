// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_EXPORTER_H_
#define COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_EXPORTER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "comet/tool/assetc/asset_exporter.h"
#include "prism/schema/value.h"

namespace comet {
namespace tool {
namespace assetc {
class ReferenceSchema;

class PrismExporter final : public AssetExporter {
 public:
  static constexpr std::string_view kReferenceKind{"data"};
  static constexpr CTStringView kExtensions[]{COMET_TCHAR("cdata")};

  [[nodiscard]] static constexpr AssetTypes DescribeAssetTypes(CTStringView) {
    return {.source_from_record = true};
  }

  PrismExporter() { compression_mode_ = resource::CompressionMode::None; }
  [[nodiscard]] static bool InputsMatch(
      const TString& root, const nlohmann::json& metadata);
  [[nodiscard]] static bool LoadSchemas(
      const ExporterRegistry& exporters, const TString& root,
      const nlohmann::json& paths,
      memory::Allocator* allocator, prism::schema::Registry& registry,
      ReferenceSchema& references, nlohmann::json& metadata, std::string& error);
  // Read only the source and its schema declarations. Never cook the
  // referenced value recursively or depend on the order of directory scans.
  [[nodiscard]] static bool InspectRecord(
      CTStringView path, const TString& root, ResourceFilesContext& context,
      std::string& name, std::string& error);

  [[nodiscard]] static bool EncodeValue(
      const prism::schema::ValueCodec& codec, const prism::schema::Type& type,
      const nlohmann::json& source, std::vector<u8>& payload,
      std::string& error);
  [[nodiscard]] bool AreInputsCurrent(
      const nlohmann::json& metadata) const override;

 protected:
  void PopulateFiles(ResourceFilesContext& context) const override;
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_EXPORTER_H_
