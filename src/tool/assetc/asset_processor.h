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
struct CookConfig {
  const internal::CompilerPaths& paths;
  memory::Allocator& allocator;
  std::span<const internal::ExporterRegistration> registrations;
  const internal::PrismBindings& bindings;
  const void* user_data{nullptr};
  bool force{false};
};

class AssetProcessor {
 public:
  explicit AssetProcessor(const CookConfig& config);
  AssetProcessor(const AssetProcessor&) = delete;
  AssetProcessor& operator=(const AssetProcessor&) = delete;

  [[nodiscard]] bool Refresh();

 private:
  enum class State : u8 { Visiting, Unchanged, Updated, Failed };

  struct RefreshResult {
    State state{State::Visiting};
    u64 version{0};
  };

  [[nodiscard]] RefreshResult RefreshAsset(
      CTStringView asset_abs_path, CTStringView asset_path, usize depth);
  [[nodiscard]] RefreshResult RefreshSource(
      const AssetExporter& exporter, CTStringView asset_abs_path,
      const TString& asset_path, usize depth);
  [[nodiscard]] State RefreshContent(nlohmann::json& metadata, usize depth);

  [[nodiscard]] bool IsRefreshNeeded(
      const AssetExporter& exporter, CTStringView asset_abs_path,
      CTStringView metadata_file_path, const nlohmann::json& metadata) const;

  const CookConfig& config_;
  ExporterRegistry exporters_;
  Map<TString, RefreshResult> results_;
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_ASSET_PROCESSOR_H_
