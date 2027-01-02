// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_ASSET_PROCESSOR_H_
#define COMET_TOOL_ASSETC_ASSET_PROCESSOR_H_

#include "comet/core.h"
#include "comet/core/essentials.h"
#include "exporter/exporter_registry.h"

namespace comet {
namespace tool {
namespace assetc {
struct AssetcConfig {
  CTStringView asset_root{};
  CTStringView resource_root{};
  CTStringView metadata_root{};
  memory::Allocator* allocator{nullptr};
  std::span<const internal::ExporterRegistration> registrations{};
  const internal::PrismBindings* bindings{nullptr};
  const void* user_data{nullptr};
  bool force{false};
};

class AssetProcessor {
 public:
  AssetProcessor() = default;
  AssetProcessor(const AssetProcessor&) = delete;
  AssetProcessor(AssetProcessor&&) = delete;
  AssetProcessor& operator=(const AssetProcessor&) = delete;
  AssetProcessor& operator=(AssetProcessor&&) = delete;
  ~AssetProcessor() = default;

  void Initialize(const AssetcConfig& config);
  void Shutdown();

  [[nodiscard]] bool Refresh();

  const TString& GetAssetsRootPath() const noexcept;
  const TString& GetResourcesRootPath() const noexcept;

 private:
  enum class RefreshResult : u8 { Unchanged, Updated, Failed };

  [[nodiscard]] RefreshResult RefreshAsset(
      CTStringView asset_abs_path, CTStringView asset_path);

  [[nodiscard]] bool IsRefreshNeeded(
      const AssetExporter& exporter, CTStringView asset_abs_path,
      CTStringView metadata_file_path) const;

  bool is_initialized_{false};
  bool is_force_refresh_{false};

  memory::Allocator* allocator_{nullptr};

  TString root_asset_path_{};
  TString root_resource_path_{};
  TString root_metadata_path_{};

  const void* user_data_{nullptr};
  ExporterRegistry exporters_{};
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_ASSET_PROCESSOR_H_
