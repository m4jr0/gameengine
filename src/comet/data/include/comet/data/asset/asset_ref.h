// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_ASSET_ASSET_REF_H_
#define COMET_DATA_ASSET_ASSET_REF_H_

#include "comet/core/serialization/string_serialization.h"
#include "comet/data/asset/asset_type.h"
#include "comet/data/resource/asset_path.h"

namespace comet {
namespace asset {
// Only whole sources can be selected by path alone. A mesh or clip also
// needs a selector within the source model.
struct Any {};

template <const AssetType& Type>
struct NativeSource {
  static_assert(Type.kind == AssetTypeKind::Native);
  static constexpr AssetType kAssetType{Type};
};

using Model = NativeSource<kModel>;
using Texture = NativeSource<kTexture>;
using Shader = NativeSource<kShader>;
using ShaderModule = NativeSource<kShaderModule>;
using Scene = NativeSource<kScene>;
using Prefab = NativeSource<kPrefab>;
}  // namespace asset

// Owns the authored path with TString's allocator and value semantics.
// Copies and moves never load, retain or release a runtime resource.
template <typename T = asset::Any>
struct AssetRef {
  static_assert(!is_fundamental_v<T> && !is_enum_v<T>);
  using Target = T;
  static constexpr bool kIsUnrestricted{is_same_v<T, asset::Any>};

  TString path{};

  [[nodiscard]] bool operator==(const AssetRef&) const = default;

  // Defer reflection until use so the target can be declared in the same
  // Prism file as the referring record.
  [[nodiscard]] static constexpr asset::AssetType GetAssetType()
    requires(!kIsUnrestricted)
  {
    if constexpr (requires { T::kAssetType; }) {
      return T::kAssetType;
    } else {
      return asset::kPrismAssetType<T>;
    }
  }

  // Empty denotes an unset reference. Require a path with @nonempty.
  [[nodiscard]] bool IsValid() const noexcept {
    return path.IsEmpty() ||
           (resource::IsCanonicalAssetPath(path.GetCTStr(), path.GetLength()) &&
            path.MeasureText().IsValid());
  }

  [[nodiscard]] usize GetLength() const noexcept { return path.GetLength(); }

  [[nodiscard]] unicode::TextMetrics MeasureText() const noexcept {
    return path.MeasureText();
  }
};

namespace reflection {
template <typename T>
struct ReflectionTraits<AssetRef<T>> {
  [[nodiscard]] static constexpr auto GetProperties() {
    return GenerateProperties(GenerateProperty("path", &AssetRef<T>::path));
  }
};
}  // namespace reflection
}  // namespace comet

#endif  // COMET_DATA_ASSET_ASSET_REF_H_
