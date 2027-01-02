// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_EXPORTER_REGISTRY_H_
#define COMET_TOOL_ASSETC_EXPORTER_EXPORTER_REGISTRY_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "comet/tool/assetc/compiler.h"

namespace comet {
namespace tool {
namespace assetc {
// Own the exporters for one asset processor. Lookups borrow the same instances
// throughout a cook, including jobs started by an exporter.
class ExporterRegistry {
 public:
  void Initialize(
      std::span<const internal::ExporterRegistration> registrations,
      const internal::PrismBindings& bindings, memory::Allocator* allocator,
      const TString& assets, const TString& resources, const TString& metadata);
  void Shutdown();

  [[nodiscard]] const AssetExporter* FindByExtension(
      CTStringView extension) const;
  [[nodiscard]] const AssetExporter* FindByKind(std::string_view kind) const;

  [[nodiscard]] const internal::PrismBindings& GetBindings() const {
    return *bindings_;
  }

 private:
  const internal::PrismBindings* bindings_{nullptr};
  struct Extension {
    CTStringView name{};
    const AssetExporter* owner{nullptr};
  };

  struct Kind {
    std::string_view name{};
    const AssetExporter* owner{nullptr};
  };

  Array<memory::UniquePtr<AssetExporter>> exporters_{};
  Array<Extension> extensions_{};
  Array<Kind> kinds_{};
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_EXPORTER_REGISTRY_H_
