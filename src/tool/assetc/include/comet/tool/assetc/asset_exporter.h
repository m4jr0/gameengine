// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_ASSET_EXPORTER_H_
#define COMET_TOOL_ASSETC_ASSET_EXPORTER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <string_view>

#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/file_system/file_system.h"
#include "comet/data/resource/resource_file.h"
#include "prism/schema/value.h"

namespace comet {
namespace tool {
namespace assetc {
class ExporterRegistry;

struct AssetDescr {
  TString asset_abs_path{};
  TString asset_path{};
  TString metadata_path{};
  nlohmann::json metadata{};
};

struct AssetExportDescr {
  const tchar* asset_abs_path{nullptr};
  const tchar* asset_path{nullptr};
  const tchar* metadata_path{nullptr};
  memory::Allocator* allocator{nullptr};
  const void* user_data{nullptr};
};

using ResourceFiles = Array<resource::ResourceFile>;

struct ResourceFilesContext {
  ResourceFilesContext(
      const ExporterRegistry& registry, const TString& root,
      memory::Allocator* storage)
      : exporters{registry},
        allocator{storage},
        files{storage},
        asset_root_{root} {}

  // Register a canonical, asset-relative UTF-8 path before reading it.
  // An invalid or missing input returns an empty path and fails this export.
  [[nodiscard]] TString TrackDependency(const std::string& path);

  // Record this schema set's codec dependencies before launching any jobs.
  // The returned codec is read-only and shared for the duration of the cook.
  [[nodiscard]] const prism::schema::ValueCodec& GetValueCodec(
      const prism::schema::Registry& registry);

  const ExporterRegistry& exporters;
  // Borrowed from CompilerHooks. Export jobs may read it concurrently.
  const void* user_data{nullptr};
  AssetDescr asset_descr{};
  memory::Allocator* allocator{nullptr};
  ResourceFiles files{};
  // Validated authoring-only inputs deliberately emit no runtime resources.
  bool source_only{false};

 private:
  friend class AssetExporter;

  const TString& asset_root_;
  bool dependency_failed_{false};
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

  // Called only for an extension declared in this exporter's kExtensions.
  [[nodiscard]] virtual bool IsCompatible(CTStringView) const { return true; }

  [[nodiscard]] const TString& GetRootResourcePath() const;
  [[nodiscard]] const TString& GetRootAssetPath() const;

 private:
  friend class AssetProcessor;
  friend class ExporterRegistry;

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

 protected:
  // One instance per cook. Finish all nested jobs before returning.
  // Append results to context.files or mark a validated source as source_only.
  virtual void PopulateFiles(ResourceFilesContext& context) const = 0;

  resource::CompressionMode compression_mode_{resource::CompressionMode::Lz4};
  TString root_asset_path_{};
  TString root_metadata_path_{};
  TString root_resource_path_{};
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_ASSET_EXPORTER_H_
