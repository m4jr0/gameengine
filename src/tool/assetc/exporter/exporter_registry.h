// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_EXPORTER_REGISTRY_H_
#define COMET_TOOL_ASSETC_EXPORTER_EXPORTER_REGISTRY_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "exporter/asset_exporter.h"

namespace comet {
namespace tool {
namespace assetc {
// Own the exporters for one asset processor. Lookups borrow the same instances
// throughout a cook, including jobs started by an exporter.
class ExporterRegistry {
 public:
  void Initialize(
      memory::Allocator* allocator, const TString& assets,
      const TString& resources, const TString& metadata);
  void Shutdown();

  [[nodiscard]] const AssetExporter* FindByExtension(
      CTStringView extension) const;
  [[nodiscard]] const AssetExporter* FindByKind(std::string_view kind) const;

 private:
  struct Entry {
    std::string_view kind{};
    memory::UniquePtr<AssetExporter> exporter{};
  };

  template <typename... Exporters>
  void RegisterAll();

  Array<Entry> entries_{};
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_EXPORTER_REGISTRY_H_
