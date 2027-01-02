// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_ASSET_TYPES_H_
#define COMET_TOOL_ASSETC_ASSET_TYPES_H_

// External. ///////////////////////////////////////////////////////////////////
#include <span>
#include <string_view>

#include "prism/schema/registry.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/data/asset/asset_type.h"

namespace comet {
namespace tool {
namespace assetc {
enum class AssetCompatibility : u8 {
  Incompatible,
  Compatible,
  NeedsInspection
};

[[nodiscard]] constexpr bool IsValidAssetType(asset::AssetType type) {
  return (type.kind == asset::AssetTypeKind::Native ||
          type.kind == asset::AssetTypeKind::PrismRecord) &&
         type.name.find('.') != std::string_view::npos &&
         prism::Metadata::IsValidKey(type.name);
}

// One source can expose several independently selectable types. These
// declarations describe what an exporter can produce, never the contents of
// an individual file. All names and subasset arrays must have static storage.
struct AssetTypes {
  asset::AssetType source{};
  std::span<const asset::AssetType> subassets{};
  // Use the Prism .cdata envelope (schemas, type, value). The root
  // structure declared by that document supplies the source identity.
  bool source_from_record{false};

  // An unrestricted source still needs a declared exporter. Plain file
  // dependencies, such as a .txt sidecar, do not have an asset type.
  [[nodiscard]] constexpr bool HasSource() const {
    return source_from_record || !source.name.empty();
  }

  [[nodiscard]] constexpr AssetCompatibility CheckSource(
      asset::AssetType expected) const {
    if (!IsValidAssetType(expected)) return AssetCompatibility::Incompatible;
    if (source_from_record &&
        expected.kind == asset::AssetTypeKind::PrismRecord) {
      return AssetCompatibility::NeedsInspection;
    }

    return source == expected ? AssetCompatibility::Compatible
                              : AssetCompatibility::Incompatible;
  }

  // Resolve a dynamic source against its actual root record, not another
  // record that happens to be present in the same schema.
  [[nodiscard]] bool MatchesRecord(
      asset::AssetType expected, const prism::schema::Type& root) const {
    return root.kind == prism::schema::Kind::Structure &&
           expected.kind == asset::AssetTypeKind::PrismRecord &&
           expected.name == root.name &&
           CheckSource(expected) != AssetCompatibility::Incompatible;
  }

  // Only inspection can confirm a particular ID exists in this source.
  [[nodiscard]] constexpr bool CanContain(asset::AssetType expected) const {
    for (const auto& type : subassets) {
      if (type == expected) return true;
    }
    return false;
  }
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_ASSET_TYPES_H_
