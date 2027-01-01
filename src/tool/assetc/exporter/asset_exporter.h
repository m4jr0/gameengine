// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_ASSET_EXPORTER_H_
#define COMET_TOOL_ASSETC_EXPORTER_ASSET_EXPORTER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "asset.h"
#include "comet/core.h"
#include "comet/core/essentials.h"
#include "comet/data.h"

namespace comet {
namespace tool {
namespace assetc {
class ExporterRegistry;

struct AssetExportDescr {
  const tchar* asset_abs_path{nullptr};
  const tchar* asset_path{nullptr};
  const tchar* metadata_path{nullptr};
  memory::Allocator* allocator{nullptr};
};

using ResourceFiles = Array<resource::ResourceFile>;

struct ResourceFilesContext {
  const ExporterRegistry& exporters;
  AssetDescr asset_descr{};
  memory::Allocator* allocator{nullptr};
  ResourceFiles files{};
  // Validated authoring-only inputs deliberately emit no runtime resources.
  bool source_only{false};
};

class AssetExporter {
 public:
  AssetExporter() = default;
  AssetExporter(const AssetExporter&) = delete;
  AssetExporter(AssetExporter&&) = delete;
  AssetExporter& operator=(const AssetExporter&) = delete;
  AssetExporter& operator=(AssetExporter&&) = delete;
  virtual ~AssetExporter() = default;

  // Exporters without a reference kind still participate in file dispatch.
  static constexpr std::string_view kReferenceKind{};

  [[nodiscard]] virtual bool AreInputsCurrent(const nlohmann::json&) const {
    return true;
  }

  [[nodiscard]] virtual bool IsCompatible(CTStringView extension) const = 0;

  [[nodiscard]] bool Process(
      const AssetExportDescr& descr, const ExporterRegistry& exporters) const;

  template <typename ResourcePath>
  void SetRootResourcePath(ResourcePath&& path) {
    root_resource_path_ = std::forward<ResourcePath>(path);
    Clean(root_resource_path_.GetTStr(), root_resource_path_.GetLength());
  }

  template <typename AssetPath>
  void SetRootAssetPath(AssetPath&& path) {
    root_asset_path_ = std::forward<AssetPath>(path);
    Clean(root_asset_path_.GetTStr(), root_asset_path_.GetLength());
  }

  void SetRootMetadataPath(const TString& path) { root_metadata_path_ = path; }

  const TString& GetRootResourcePath() const;
  const TString& GetRootAssetPath() const;

 protected:
  virtual void PopulateFiles(ResourceFilesContext& context) const = 0;

  resource::CompressionMode compression_mode_{resource::CompressionMode::Lz4};
  TString root_asset_path_{};
  TString root_metadata_path_{};
  TString root_resource_path_{};
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_ASSET_EXPORTER_H_
