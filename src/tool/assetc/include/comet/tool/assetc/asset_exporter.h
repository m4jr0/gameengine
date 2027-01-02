// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_ASSET_EXPORTER_H_
#define COMET_TOOL_ASSETC_ASSET_EXPORTER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>

#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/file_system/file_system.h"
#include "comet/data/resource/resource_file.h"
#include "comet/tool/assetc/asset_types.h"
#include "prism/schema/value.h"

namespace comet {
namespace tool {
namespace assetc {
class ExporterRegistry;
namespace internal {
struct CompilerPaths;
}  // namespace internal

[[nodiscard]] constexpr bool IsSameExtension(CTStringView a, CTStringView b) {
  if (a.GetLength() != b.GetLength()) return false;
  for (usize i{0}; i < a.GetLength(); ++i) {
    if (a[i] != b[i]) return false;
  }
  return true;
}

struct AssetDescr {
  TString asset_abs_path{};
  TString asset_path{};
  TString metadata_path{};
  nlohmann::json metadata{};
};

using ResourceFiles = Array<resource::ResourceFile>;

// Both kinds track the file itself. Only content dependencies follow
// changes to the target's own inputs and exporter revision.
enum class DependencyKind : u8 { Reference, Content };

// One context per source. Serialize writes to files and metadata, including
// TrackDependency and GetValueCodec. Join every job before PopulateFiles returns.
struct ResourceFilesContext {
  ResourceFilesContext(
      const ExporterRegistry& registry, const TString& root,
      memory::Allocator* storage)
      : exporters{registry},
        allocator{storage},
        files{storage},
        asset_root_{root} {}

  // Query support without opening the file or adding a dependency.
  [[nodiscard]] AssetTypes GetAssetTypes(CTStringView path) const;

  // Register a canonical, asset-relative UTF-8 path before reading it.
  // An invalid or missing input returns an empty path and fails this export.
  // This returns the source path. Content dependencies are resolved after
  // PopulateFiles joins its jobs, before publishing any consumer outputs.
  [[nodiscard]] TString TrackDependency(
      const std::string& path, DependencyKind kind = DependencyKind::Content);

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

  // Optional static declaration per supported extension. Keep it pure:
  // registration validates it before constructing any exporter instances.
  [[nodiscard]] static constexpr AssetTypes DescribeAssetTypes(CTStringView) {
    return {};
  }

  [[nodiscard]] virtual bool AreInputsCurrent(const nlohmann::json&) const {
    return true;
  }

  // Called only for an extension declared in this exporter's kExtensions.
  [[nodiscard]] virtual bool IsCompatible(CTStringView) const { return true; }

  // Available during exporter callbacks, after construction. Do not retain
  // references past the cook.
  [[nodiscard]] const TString& GetRootResourcePath() const;
  [[nodiscard]] const TString& GetRootAssetPath() const;
  [[nodiscard]] const TString& GetRootMetadataPath() const;

 private:
  friend class AssetProcessor;
  friend class ExporterRegistry;

  [[nodiscard]] bool Prepare(ResourceFilesContext& context) const;
  [[nodiscard]] bool Publish(ResourceFilesContext& context) const;

  // Prepared once before discovery. All exporters borrow the same paths
  // until the cook and its nested jobs have finished.
  const internal::CompilerPaths* paths_{nullptr};

 protected:
  // One instance per cook. Finish all nested jobs before returning.
  // Append results to context.files or mark a validated source as source_only.
  virtual void PopulateFiles(ResourceFilesContext& context) const = 0;

  resource::CompressionMode compression_mode_{resource::CompressionMode::Lz4};
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_ASSET_EXPORTER_H_
