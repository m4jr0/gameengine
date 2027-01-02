// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_ASSET_ASSET_TYPE_H_
#define COMET_DATA_ASSET_ASSET_TYPE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/reflection/reflection_traits.h"

namespace comet {
namespace asset {
// Source identity is independent of the cooked ResourceTypeId and of any
// loaded handle. Keep the full name so a hash collision cannot change a match.
// A Prism record named comet.asset.Model cannot impersonate an imported model.
enum class AssetTypeKind : u8 { Native, PrismRecord };

struct AssetType {
  // Borrowed from a static declaration or from a live Prism schema.
  std::string_view name{};
  AssetTypeKind kind{AssetTypeKind::Native};

  constexpr bool operator==(const AssetType&) const = default;
};

template <reflection::Reflected T>
  requires requires { reflection::ReflectionTraits<T>::kPrismName; }
inline constexpr AssetType kPrismAssetType{
    reflection::ReflectionTraits<T>::kPrismName, AssetTypeKind::PrismRecord};

inline constexpr AssetType kModel{"comet.asset.Model"};
inline constexpr AssetType kMesh{"comet.asset.Mesh"};
inline constexpr AssetType kSkeleton{"comet.asset.Skeleton"};
inline constexpr AssetType kAnimationClip{"comet.asset.AnimationClip"};
inline constexpr AssetType kMaterial{"comet.asset.Material"};
inline constexpr AssetType kTexture{"comet.asset.Texture"};
inline constexpr AssetType kShader{"comet.asset.Shader"};
inline constexpr AssetType kShaderModule{"comet.asset.ShaderModule"};
inline constexpr AssetType kScene{"comet.asset.Scene"};
inline constexpr AssetType kPrefab{"comet.asset.Prefab"};
}  // namespace asset
}  // namespace comet

#endif  // COMET_DATA_ASSET_ASSET_TYPE_H_
